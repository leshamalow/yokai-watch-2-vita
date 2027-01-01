// for tests of places only: where the signs would be in their picture, without a GPU to draw them
#include "gxm/marks.h"
compose::Box marks::at(Mark) { return {0, 0, 32, 32}; }
backend::Image *marks::picture() { return nullptr; }
