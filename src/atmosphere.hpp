#pragma once

#include "render.hpp"
#include "contact-rig.hpp"
#include <filesystem>

void northSound(double pan=0,double strength=1,bool ambient=false);
void northGeometry(Geometry& geometry,bool proxy);
void witnessHead(Geometry& shape,Geometry* movingJaw=nullptr);
Vec witnessSocket(int side);
void witnessEye(Geometry& shape,bool clouded);
void witnessSound(double pan,double strength);
void forestAudio(bool enabled,double gain,bool night);
void witnessPresenceAudio(double pressure,double stance,double pan);
// Set the listener medium on the shared SDL mixer before its next fill.
void campaignWaterAudio(bool submerged,double scale,double stroke,double hullDrive=0.);
// End the current world audio session without closing the shared menu device.
void resetWorldAudio();
// Procedural, soft surface footsteps. Uses the existing bounded SDL mixer.
void pulseFeedbackSound(int cue);
void toolImpactSound(int material,double strength,double scale);
void footstepSound(int material,double strength,unsigned alternation,double scale=1);
// Tuxedo kitten Settings button: one short original procedural meow.
void tuxedoKittenMeow();
void loadCreatureVoices(const std::filesystem::path& assets);
void creatureVoice(int identity,bool imitation,double pan,double strength,bool speech=false,bool ambient=false);

// Each rigid section is built once in bone space. The same posed triangles are
// used by the renderer and by the shot query, including the hands and mask.
class WitnessSkin {
    Geometry trunk, neck;
    bool proxy{};
    std::array<Geometry,2> hands,feet,sleeves;
    struct Finger {std::array<Vec,3> pivots{};std::array<Geometry,3> segments;};
    std::array<std::array<Finger,5>,2> fingers;
public:
    void build(bool distant);
    void pose(Geometry& mesh,const contact::Pose& pose) const;
};
