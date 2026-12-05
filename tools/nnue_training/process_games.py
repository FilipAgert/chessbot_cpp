import re
from dataclasses import dataclass
from pathlib import Path
import chess
from feature import Feature
from accumulator import ApsACC
import argparse
# Assumes you have a `piece.py` defining `Piece` and `Color` (e.g., IntEnum / ints)
from piece import Piece, Color

# Regex matches: <FEN> "<OUTCOME>" where outcome is 0-1, 1-0, or 1/2-1/2
LINE_PATTERN = re.compile(r'^\s*(.+?)\s+"(0-1|1-0|1/2-1/2)";')

OUTCOME_MAP = {
    "-1": "0-1",
    "0-1": "1/2-1/2",
    "1-0": "1-0",
}
def _to_project_color(chess_color: chess.Color) -> Color:
    """Adapt python-chess boolean color (True=White, False=Black) to your Color type."""
    return Color(1 if chess_color == chess.WHITE else 0)


def _to_project_piece(chess_piece_type: chess.PieceType) -> Piece:
    """Adapt python-chess piece_type (1..6: PAWN..KING) to your Piece type."""
    match chess_piece_type:
        case chess.PAWN:
            return Piece.PAWN
        case chess.BISHOP:
            return Piece.BISHOP
        case chess.QUEEN:
            return Piece.QUEEN
        case chess.KING:
            return Piece.KING
        case chess.ROOK:
            return Piece.ROOK
        case chess.KNIGHT:
            return Piece.KNIGHT
        case _:
            raise ValueError("Unknown enum")


def extract_features(board: chess.Board, acc) -> list[int]:
    """Extract all feature indices for a given board position."""
    w_king = board.king(chess.WHITE)
    b_king = board.king(chess.BLACK)
    if w_king is None or b_king is None:
        raise ValueError(f"Position missing a king: {board.fen()}")

    indices: list[int] = []
    for square, piece in board.piece_map().items():
        # Choose king location context (here using the piece's own side's king;
        # swap or pass perspective king if your feature set uses opponent/STM king).
        king_sq = w_king if piece.color == chess.WHITE else b_king

        feat = Feature(
            kingloc=king_sq,
            piece=_to_project_piece(piece.piece_type),
            side=_to_project_color(piece.color),
            square=square,
        )
        indices.append(acc.key(feat))

    return indices
def board_from_loose_fen(fen: str) -> chess.Board:
    """Build a chess.Board even when half-move or full-move clocks are missing/invalid."""
    parts = fen.strip().split()
    if len(parts) < 4:
        raise ValueError(f"FEN missing required fields (need at least 4): {fen!r}")

    # Keep piece placement, active color, castling rights, and en-passant square;
    # replace or supply safe default halfmove (0) and fullmove (1) clocks.
    normalized_fen = " ".join(parts[:4] + ["0-1", "1-0"])
    return chess.Board(normalized_fen)

def _parse_record(line: str, line_num: int) -> tuple[str, str, float | None]:
    """Return (fen, outcome_str, eval_score) from either '<fen> "<outcome>";' or '<fen>,<outcome>,<eval>'."""
    match = LINE_PATTERN.match(line)
    if match:
        fen, outcome = match.group(1).strip(), match.group(2)
        return fen, outcome, None

    parts = [p.strip() for p in line.split(",")]
    if len(parts) not in (2, 3):
        raise ValueError(f"Malformed line {line_num}: {line!r}")

    fen, raw_outcome = parts[0], parts[1]
    if not fen or raw_outcome not in OUTCOME_MAP:
        raise ValueError(f"Invalid fen or outcome on line {line_num}: {line!r}")

    outcome_str = OUTCOME_MAP[raw_outcome]

    eval_score: float | None = None
    if len(parts) == 3 and parts[2] != "":
        try:
            eval_score = float(parts[2])
        except ValueError as exc:
            raise ValueError(f"Invalid eval value on line {line_num}: {parts[2]!r}") from exc

    return fen, outcome_str, eval_score


def preprocess_file(input_path: Path, output_path: Path,accumulator:str) -> int:
    acc = ApsACC()
    num_blocks = 0

    with input_path.open("r", encoding="utf-8") as fin, output_path.open("w", encoding="utf-8") as fout:
        fout.write(f"{accumulator}\n")
        for line_num, raw_line in enumerate(fin, start=1):
            line = raw_line.strip()
            if not line:
                continue

            fen, outcome, eval_score = _parse_record(line, line_num)
            board = board_from_loose_fen(fen)
            feature_indices = extract_features(board, acc)

            fout.write(f'{fen} "{outcome}"\n')
            if eval_score is not None:
                fout.write(f"eval {eval_score}\n")
            for idx in feature_indices:
                fout.write(f"{idx}\n")

            num_blocks += 1
            if line_num % 10000 == 0:
                print(line_num, "lines processed")

    return num_blocks

if __name__ == "__main__":
    ar = argparse.ArgumentParser()
    ar.add_argument("input",type=str)
    ar.add_argument("output",type=str)
    ar.add_argument("accumulator",type=str, choices="APSAcc",required=True)
    args = ar.parse_args()
    in_file=args.input
    out_file=args.output
        
    in_file = Path(in_file)
    out_file = Path(out_file)
    count = preprocess_file(in_file, out_file, args.accumulator)
    print(f"Wrote {count} blocks to {out_file}")