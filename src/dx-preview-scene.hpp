#pragma once
// One shared geometry scene for DX11, DX12, and hardware-independent tests.
// Scene packets are deliberately independent so frustum culling is testable.
#include "dx-scene.hpp"
namespace dxscene {
inline Scene makePreviewScene(){
    Scene scene;
    Geometry ground;
    ground.box({-7,-.80,-2},{7,-.65,13},0,{.20f,.32f,.20f});
    append(scene,ground);
    Geometry path;
    path.box({-7,-.67,2.15},{7,-.60,2.85},0,{.45f,.37f,.25f});
    append(scene,path);
    Geometry leftTree;
    leftTree.tube({-3,-.6,4.8},{-3,3.8,4.8},.37,1,{.45f,.26f,.13f},12);
    leftTree.stone({-3,4.05,4.8},1.50,2,{.15f,.48f,.24f},9,18);
    append(scene,leftTree);
    Geometry rightTree;
    rightTree.tube({3,-.6,8},{3,2.7,8},.32,1,{.41f,.26f,.14f},12);
    rightTree.stone({3,2.9,8},1.37,2,{.22f,.48f,.27f},9,18);
    append(scene,rightTree);
    Geometry firstRock;
    firstRock.stone({-.2,-.42,6.2},.75,3,{.46f,.50f,.56f},9,16);
    append(scene,firstRock);
    Geometry secondRock;
    secondRock.stone({1.8,-.42,3.6},.41,3,{.53f,.49f,.46f},7,12);
    append(scene,secondRock);
    // Extra geometry is intentionally out of the orbiting preview camera's
    // view, so the diagnostics exercise real exclusion rather than a scene
    // where every object is visible from every sampled position.
    Geometry distantLeft;
    distantLeft.tube({-45,-.6,5},{-45,4.2,5},.42,1,{.45f,.26f,.13f},12);
    distantLeft.stone({-45,4.5,5},1.7,2,{.15f,.48f,.24f},9,18);
    append(scene,distantLeft);
    Geometry distantRight;
    distantRight.stone({48,-.42,5},1.3,3,{.46f,.50f,.56f},9,16);
    append(scene,distantRight);
    return scene;
}
inline const Scene& previewScene(){
    static const Scene scene=makePreviewScene();
    return scene;
}
}
