#pragma once
#include "render.hpp"
#include "goblin-social.hpp"

namespace settlement {
// Rigid armor is bound to its owning joint. Flexible pieces have overlapping
// cuffs at each joint, so no whole-character rocking or detached hands.
class GoblinRig {
    static constexpr std::size_t JointBudget=7+2*(8+5*3);
    struct Bone { int parent; Vec pivot; Geometry mesh; };
    std::vector<Bone> bones;
    // Indexed animation skin: each uniquely skinned vertex is transformed once.
    // A single immutable triangle index buffer retains the complete silhouette.
    std::vector<Geometry> compactBones;
    Geometry compactWeapon;
    std::vector<unsigned> skinElements;
    void compactSkin();
    int pelvis{},spine{},chest{},neck{},head{},scarf{},tabard{},role{};
    Geometry armament;
    struct Side {int shoulder,upper,elbow,wrist,hip,knee,ankle,toe; std::array<std::array<int,3>,5> digit;};
    std::array<Side,2> sides{};
    int add(int parent,Vec pivot);
public:
    void build(bool distant,int weaponClass=0);
    void pose(Geometry& out,double phase,double motion,double idle,double collapse=0,
              double look=0,double attack=-1,int piece=-1,bool indexed=false,
              double turn=0,double duty=0,
              const std::array<Vec,2>* footTargets=nullptr, Vec impact={}, double brace=0., goblin_social::Pose social={}) const;
    void poseIndexed(Geometry& out,double phase,double motion,double idle,
                     double look,double attack,double turn,double duty,
                     const std::array<Vec,2>* footTargets=nullptr, Vec impact={}, double brace=0., goblin_social::Pose social={}) const{
        pose(out,phase,motion,idle,0,look,attack,-1,true,turn,duty,footTargets,impact,brace,social);
    }
    const std::vector<unsigned>& skinIndices() const {return skinElements;}
    std::size_t compactVertexCount() const {
        std::size_t n=compactWeapon.points.size();
        for(const auto& bone:compactBones)n+=bone.points.size();
        return n;
    }
    std::size_t sourceVertexCount() const {
        std::size_t n=armament.points.size();
        for(const auto& bone:bones)n+=bone.mesh.points.size();
        return n;
    }
    std::size_t jointCount() const {return bones.size();}
};
void goblinAnimationTests();
}
