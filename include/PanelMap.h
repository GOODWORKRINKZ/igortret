#pragma once

#include <stdint.h>

namespace igortret {

// How the two panels of the mirror hang and which of them is the first half of the row of lights
// that the library sees.
//
// They are put together in the plainest way: one above the other, both upright, the first half
// above. The whole mirror now stands on its head, two quarter turns.
struct PanelMap {
  bool firstIsLower = false;
  bool upperIsTurned = false;
  bool lowerIsTurned = false;
  uint8_t quarterTurns = 2;  // of the whole mirror on the wall, clockwise

  static constexpr int kSide = 64;
  static constexpr int kRows = 32;  // of one panel

  struct Place {
    int column;
    int row;
  };

  // A place on the panels as they are wired, 128 x 32, for a place of the picture, 64 x 64.
  Place onChain(int column, int row) const {
    const Place wall = turned(column, row);
    const bool upper = wall.row < kRows;
    Place place{wall.column, upper ? wall.row : wall.row - kRows};
    if (upper ? upperIsTurned : lowerIsTurned) {
      place = Place{kSide - 1 - place.column, kRows - 1 - place.row};
    }
    const bool first = upper != firstIsLower;
    return Place{place.column + (first ? 0 : kSide), place.row};
  }

  // The same the other way round: where in the picture the first light of a panel is, 0 or 1,
  // and how far it is from there to the next light of its row and to its next row.
  struct Walk {
    Place first;
    Place alongRow;
    Place toNextRow;
  };

  Walk walk(int panel) const {
    const Place first = find(panel * kSide, 0);
    const Place beside = find(panel * kSide + 1, 0);
    const Place below = find(panel * kSide, 1);
    return Walk{first,
                Place{beside.column - first.column, beside.row - first.row},
                Place{below.column - first.column, below.row - first.row}};
  }

 private:
  // Looks through the whole picture; it is done once, when the panels are hung.
  Place find(int chainColumn, int chainRow) const {
    for (int row = 0; row < kSide; ++row) {
      for (int column = 0; column < kSide; ++column) {
        const Place place = onChain(column, row);
        if (place.column == chainColumn && place.row == chainRow) {
          return Place{column, row};
        }
      }
    }
    return Place{0, 0};
  }

  // The panels are turned with the mirror, so the picture is turned the other way.
  Place turned(int column, int row) const {
    switch (quarterTurns % 4U) {
      case 1:
        return Place{row, kSide - 1 - column};
      case 2:
        return Place{kSide - 1 - column, kSide - 1 - row};
      case 3:
        return Place{kSide - 1 - row, column};
      default:
        return Place{column, row};
    }
  }
};

}  // namespace igortret
