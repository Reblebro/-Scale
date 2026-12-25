#pragma once
#include "render.hpp"
#include "atmosphere.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

struct WorldFileStamp {
    std::uintmax_t size{};
    std::filesystem::file_time_type modified{};
    bool operator==(const WorldFileStamp&) const=default;
};
enum class WorldLaunchIssue { None,Empty,Pending,Backup,Seed,Registration };
struct WorldEntry {
    std::filesystem::path save;
    std::string name;
    bool saved{};
    std::string played;
    std::optional<WorldFileStamp> dataStamp{},nameStamp{},seedStamp{},pendingStamp{},backupStamp{},registrationStamp{};
    WorldLaunchIssue launchIssue{WorldLaunchIssue::None};
    bool canLaunch() const{return launchIssue==WorldLaunchIssue::None;}
    bool emptySave() const{return saved&&dataStamp&&dataStamp->size==0;}
    bool sameRevision(const WorldEntry& other) const{
        return save==other.save&&name==other.name&&saved==other.saved&&
            dataStamp==other.dataStamp&&nameStamp==other.nameStamp&&seedStamp==other.seedStamp&&
            pendingStamp==other.pendingStamp&&backupStamp==other.backupStamp&&
            registrationStamp==other.registrationStamp&&launchIssue==other.launchIssue;
    }
};

class WorldLibrary {
    std::filesystem::path original;
public:
    explicit WorldLibrary(std::filesystem::path save):original(std::move(save)) {}
    std::vector<WorldEntry> list() const;
    bool hasSaveLocation() const {return !original.empty();}
    bool isOriginal(const std::filesystem::path& save) const {return save==original;}
    WorldEntry create(std::string_view name,std::string_view seed={}) const;
    // Only registered worlds in this library, never the settings or assets.
    void erase(const std::vector<std::filesystem::path>& saves) const;
    void eraseListed(const std::vector<WorldEntry>&,bool all) const;
};

class SaveLock {
#ifdef _WIN32
    void* lockHandle=nullptr;
#else
    int descriptor=-1;
#endif
public:
    explicit SaveLock(const std::filesystem::path& save);
    ~SaveLock();
    SaveLock(const SaveLock&)=delete;
    SaveLock& operator=(const SaveLock&)=delete;
};

struct LockedWorldSelection {
    std::filesystem::path save;
    std::unique_ptr<SaveLock> lock;
};

class WorldPicker {
    Renderer& renderer;
    WorldLibrary library;
    std::vector<WorldEntry> entries;
    std::string seed;
    bool editingSeed{},nameRejected{},seedRejected{};
    std::size_t nameAt{},seedAt{};
    std::string name,notice;
    std::filesystem::path updaterStatusPath;
    std::string updaterDisplay;
    double updaterPoll{};
    std::size_t cursor{};
    double wheelSteps{};
    bool editing{},leave{},coopFocus{},coopRequested{};
    int deleteMode{}; // 0 normal, 1 selected, 2 all
    void requestDelete(bool all);
    void confirmDelete();
    double angle{};
    double attention{}; // Brief interest in the menu after world selection changes.
    Mesh scene,sceneGlow,predator,predatorHead,predatorJaw;
    std::array<Mesh,2> predatorEyes;
    WitnessSkin menuSkin;
    contact::Rig menuRig;
    contact::Pose menuVisualPose{};  // World-space stabilized menu-only render pose.
    contact::Frame menuVisualFrame{};
    bool menuVisualReady{};
    double poseAge{};
    bool poseDirty{true};
    std::optional<WorldEntry> chosen;
    void activate();
    void setEditing(bool value);
    std::string_view creationUnavailable() const;
    void move(int delta);
public:
    WorldPicker(Renderer& draw,const std::filesystem::path& original,const std::filesystem::path& recent={});
    ~WorldPicker();
    void key(int key);
    void text(std::string_view input);
    void wheel(double amount);
    void click(float x,float y,int width,int height);
    void update(double dt);
    void draw(int width,int height);
    void error(std::string message){notice=std::move(message);}
    void setUpdaterRoot(std::filesystem::path base);
    // Owns the same slot lock the game should retain for its whole session.
    std::optional<LockedWorldSelection> lockedSelection();
    std::optional<std::filesystem::path> selection();
    bool consumeCoopRequest(){bool result=coopRequested;coopRequested=false;return result;}
    bool finished() const {return leave;}
    void verify();
};
void worldLibraryTests();
void worldPickerPlayTests(Renderer& renderer,const std::filesystem::path& preview={});
