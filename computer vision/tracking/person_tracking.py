from pathlib import Path

import cv2
import numpy as np
from ultralytics import YOLOE


class ObjectTracker:

    # Minimum share of red pixels inside a box to count as a "red object"
    RED_RATIO_MIN = 0.5

    def __init__(self, imgsz=640, conf=0.2):
        # Load the weights from the project root, so it works from any folder
        root = Path(__file__).resolve().parents[2]
        self.model = YOLOE(str(root / "yoloe-11s-seg-pf.pt"))
        self.imgsz = imgsz
        self.conf = conf

    def _red_ratio(self, frame, x1, y1, x2, y2):
        h, w = frame.shape[:2]
        x1, y1 = max(0, x1), max(0, y1)
        x2, y2 = min(w, x2), min(h, y2)

        # Look only at the center of the box to ignore background at the edges
        bw, bh = x2 - x1, y2 - y1
        x1 += int(bw * 0.2)
        x2 -= int(bw * 0.2)
        y1 += int(bh * 0.2)
        y2 -= int(bh * 0.2)

        crop = frame[y1:y2, x1:x2]
        if crop.size == 0:
            return 0.0

        hsv = cv2.cvtColor(crop, cv2.COLOR_BGR2HSV)

        # Red wraps around the hue scale, so two ranges are needed
        low = cv2.inRange(hsv, (0, 120, 70), (10, 255, 255))
        high = cv2.inRange(hsv, (170, 120, 70), (180, 255, 255))
        mask = cv2.bitwise_or(low, high)

        return float(np.count_nonzero(mask)) / mask.size

    def track(self, frame):
        results = self.model.track(
            frame,
            persist=True,
            tracker="botsort.yaml",   # camera moves with the turret: BoT-SORT compensates
            conf=self.conf,
            imgsz=self.imgsz,
            verbose=False
        )

        tracked_frame = frame.copy()
        tracked_objects = []

        if results[0].boxes.id is not None:
            boxes = results[0].boxes

            for box, track_id, cls, conf in zip(boxes.xyxy, boxes.id, boxes.cls, boxes.conf):
                x1, y1, x2, y2 = map(int, box)
                track_id = int(track_id)
                label = self.model.names[int(cls)]

                # Skip anything that is not red
                if self._red_ratio(frame, x1, y1, x2, y2) < self.RED_RATIO_MIN:
                    continue

                center_x = (x1 + x2) // 2
                center_y = (y1 + y2) // 2

                # Draw only the red objects
                cv2.rectangle(tracked_frame, (x1, y1), (x2, y2), (0, 0, 255), 2)
                cv2.putText(
                    tracked_frame,
                    f"{label} #{track_id}",
                    (x1, max(20, y1 - 8)),
                    cv2.FONT_HERSHEY_SIMPLEX,
                    0.6,
                    (0, 0, 255),
                    2
                )

                tracked_objects.append({
                    "id": track_id,
                    "label": label,
                    "conf": float(conf),
                    "bbox": (x1, y1, x2, y2),
                    "center_x": center_x,
                    "center_y": center_y
                })

        return tracked_frame, tracked_objects


PersonTracker = ObjectTracker