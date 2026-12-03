from feature import Feature


class ApsACC:
    NUM_FEATURES=768
    def key(self,f:Feature):
        return f.side_to_move*self.NUM_FEATURES/2 + (f.piece-1)*64 + f.square