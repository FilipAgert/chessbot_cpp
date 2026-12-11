from feature import Feature


class ApsACC:
    NUM_FEATURES=768
    def key(self,f:Feature):
        return int(f.side.value) * (self.NUM_FEATURES // 2) + (int(f.piece.value) - 1) * 64 + int(f.square)




def from_str(string: str):
    if string.lower()=="apsacc":
        return ApsACC()