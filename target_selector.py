class TargetSelector:
    """Locks onto one person ID and keeps it until it's lost for lost_frames.

    Without this, the turret would jump between people every frame.
    """

    def __init__(self, lost_frames=15):
        self.target_id = None
        self.missing = 0
        self.lost_frames = lost_frames

    @staticmethod
    def _area(p):
        x1, y1, x2, y2 = p["bbox"]
        return (x2 - x1) * (y2 - y1)

    def select(self, persons):
        # Keep the current target if it's still visible
        if self.target_id is not None:
            for p in persons:
                if p["id"] == self.target_id:
                    self.missing = 0
                    return p

            self.missing += 1
            if self.missing < self.lost_frames:
                return None  # briefly lost: hold, don't switch yet
            self.target_id = None

        if not persons:
            return None

        # New target: the largest (usually closest) person
        p = max(persons, key=self._area)
        self.target_id = p["id"]
        self.missing = 0
        return p

    def reset(self):
        self.target_id = None
        self.missing = 0
