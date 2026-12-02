#pragma once
namespace horizon {
constexpr int fieldProgramCount=6;
constexpr int initialFieldPrograms=4;
// Two ordinary depth programs retain the full lighting implementation.
// Two log-depth programs specialize only the already-inactive canopy.
// Full-shadow log-depth remains available if the camera configuration
// requests that combination; no settings or geometry are suppressed.
constexpr int fieldProgramIndex(bool logDepth,bool clipped,bool canopyActive){
    return (logDepth?(canopyActive?4:2):0)+(clipped?1:0);
}
constexpr bool fieldProgramWithoutCanopy(int i){return i==2 || i==3;}
constexpr bool fieldProgramLogDepth(int i){return i>=2;}
constexpr bool fieldProgramClipped(int i){return (i&1)!=0;}
}
