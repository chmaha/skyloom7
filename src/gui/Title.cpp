#include "Banks.hpp"

namespace ambience
{

namespace
{
#include "title.inc"

const TitleData kTitle = { kTitleOff, kTitleNum, kTitleW, kTitleY0, kTitleY1, kTitleEdges, kTitleCap };
}

const TitleData& skyloomTitle() { return kTitle; }

}
