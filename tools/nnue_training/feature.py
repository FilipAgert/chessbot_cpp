from dataclasses import dataclass
from piece import Piece, Color


@dataclass(frozen=True)
class Feature:
    kingloc:int
    piece:Piece
    side_to_move:Color
    square:int

