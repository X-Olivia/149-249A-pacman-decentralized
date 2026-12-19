"""Tape maze: intersections, and which moves are possible from each one.

Layout format (ASCII). Each character is CELL_CM cm of floor:
  '+'  intersection (including corners and dead ends)
  '-'  road running left-right
  '|'  road running up-down
  ' '  no tape

Directions are in degrees in screen coordinates (y points down):
0 = right (+x), 90 = down (+y), 180 = left, 270 = up.
"""

CELL_CM = 15.0  # cm of floor per layout character

DEFAULT_LAYOUT = """
+--+--+--+
|  |  |  |
|  |  |  |
+--+--+--+
|  |  |  |
|  |  |  |
+--+--+--+
|  |  |  |
|  |  |  |
+--+--+--+
|  |  |  |
|  |  |  |
+--+--+--+
"""

DIRECTION_STEP = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}


class Maze:
  def __init__(self, layout=DEFAULT_LAYOUT, cell=CELL_CM):
    self.cell = cell
    grid = layout.strip("\n").splitlines()

    def char(col, row):
      if 0 <= row < len(grid) and 0 <= col < len(grid[row]):
        return grid[row][col]
      return " "

    # intersection (col, row) -> {direction: intersection that road leads to}
    self.moves = {(col, row): {}
                  for row, line in enumerate(grid)
                  for col, ch in enumerate(line) if ch == "+"}

    # follow the road out of each intersection until the next '+'
    for (col, row), moves in self.moves.items():
      for direction, (dc, dr) in DIRECTION_STEP.items():
        road = "-" if dc else "|"
        c, r = col + dc, row + dr
        if char(c, r) != road:
          continue  # no road this way
        while char(c, r) == road:
          c, r = c + dc, r + dr
        if char(c, r) != "+":
          raise ValueError(f"road from {(col, row)} going {direction} deg "
                           f"doesn't end at a '+'")
        moves[direction] = (c, r)

    self.intersections = set(self.moves)
    self.width = max(c for c, _ in self.intersections) * cell
    self.height = max(r for _, r in self.intersections) * cell

  def position(self, intersection):
    """(x, y) in cm of an intersection."""
    col, row = intersection
    return col * self.cell, row * self.cell
