#pragma once

#include "face/Canvas.h"

namespace igortret::display {

// Grandfather Frost of the New Year night (NewYear.h). `since` is seconds after midnight, negative while the old year
// lasts: he looks out from behind the tree, at midnight jumps out of there and dances until the picture is taken away.
void paintMoroz(float since, face::Canvas& canvas);

// Whether he is behind the tree at this moment: then the tree is painted after him, otherwise before.
bool isMorozBehindTree(float since);

}  // namespace igortret::display
