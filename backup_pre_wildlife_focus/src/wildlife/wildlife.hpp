// Animals in the reserve: a compact finite-state behaviour per species family. Deterministic under a fixed seed.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "assets/assets.hpp"
#include "render/renderer.hpp"
#include "wildlife/animation.hpp"
#include "wildlife/behaviour.hpp"
#include "wildlife/perception.hpp"
#include "world/rng_scatter.hpp"
#include "world/world.hpp"

namespace wl::wildlife {

enum class Family { Deer, SmallMammal, Fox, Wader, Duck, GroundBird, Elephant, BigCat, Equid };   // the last three: introduced safari wildlife

// New values are added at the end only: scripted-run logs and the state hash store the number.
enum class Behaviour { Idle, Graze, Drink, Walk, Trot, Alert, Flee, Strike, TakeOff, Fly, Land, Float, Swim, Dabble, Peck, Browse, Scent };

const char* behaviourLabel(Behaviour b);
float behaviourMomentValue(Behaviour b);

struct Species {
    std::string id;       // model name
    std::string name;     // common name
    std::string latin;
    Family family;
    float walkSpeed, trotSpeed, runSpeed;
    float bodyLength;     // metres, used for terrain alignment
    float bodyRadius;     // metres, used for steering and AF
    glm::vec3 coat{1.f};
    float furLen = 0.f;   // metres, 0 = feathers (no shells)
    uint32_t noFurMask = 0;
    SenseProfile senses;                       // radii and meter thresholds (thresholds come from the behaviour profile)
    const BehaviourProfile* profile = nullptr; // how this species reacts (behaviour.hpp)
    RigInfo rig;
    int cIdle = -1, cWalk = -1, cTrot = -1, cRun = -1, cEat = -1, cFly = -1, cStrike = -1, cFloat = -1, cSwim = -1, cDabble = -1, cPeck = -1;
};

struct Animal {
    int id = 0;            // 1-based, photo subject id
    Species* sp = nullptr;
    glm::vec2 pos{0}, vel{0};
    float y = 0, flightH = 0;
    float yaw = 0, targetYaw = 0;
    float pitch = 0, roll = 0;
    float speed = 0;
    Behaviour behaviour = Behaviour::Idle;
    float timer = 0;
    glm::vec2 target{0};
    int leader = -1;       // herd follower index
    glm::vec2 followOffset{0};
    DisturbanceState dist;
    AnimPlayer anim;
    float lookWeight = 0;
    float tint = .5f;
    float scale = 1.f;
    Pcg32 rng;
    glm::vec2 home{0};
    glm::vec3 headPos{0}, headFwd{0, 0, 1};
    glm::mat4 world{1.f};
    int jointOffset = 0;
    float distToPlayer = 1e9f;
    bool poseValid = false;
    int skipFrames = 0;
    bool seenByPlayer = false;
    BrainState brain;              // reaction state for species with a behaviour profile
    glm::vec2 fleeOrigin{0};       // where the current flight began
    float fleeT = 0;               // seconds into the current flight (drives the hare's zigzag)
    glm::vec2 flightGoal{0};       // where a flushed flock is heading; held by the flock leader so every member lands in one place
    bool flightGoalSet = false;
    Animal() : rng(1) {}
};

struct PlayerInfo {
    glm::vec3 pos{0};
    float speed = 0;
    bool crouched = false;
};

struct RayHit {
    int animal = -1;
    float distance = 1e9f;
};

class Wildlife {
public:
    bool init(assets::AssetCache& assets, world::World& world, uint64_t seed);
    void fixedUpdate(const PlayerInfo& player, float dt);  // fixed step
    // Evaluates all poses `extra` seconds past the last fixed step and fills palette + draw list.
    void buildFrame(float extra, const glm::vec3& cameraPos, float lodScale);
    const std::vector<glm::mat4>& palette() const { return palette_; }
    const std::vector<render::AnimalDraw>& draws() const { return draws_; }
    std::vector<Animal>& animals() { return animals_; }
    const std::vector<Species>& species() const { return species_; }
    RayHit raycast(glm::vec3 origin, glm::vec3 dir, float maxDist) const;
    glm::vec3 subjectPoint(int animal) const;  // for tracking AF: head when known
    Animal* nearest(glm::vec3 p, const std::string& speciesId);
    Animal* byId(int id) { return (id >= 1 && id <= int(animals_.size())) ? &animals_[id - 1] : nullptr; }
    uint64_t stateHash() const;  // determinism check
    void reset();                // back to the seeded starting state, so scripted tests can repeat a scenario exactly
    // Head positions feed the next pose's head-look direction, so a photograph that renders many sub-frames (and tiles) restores
    // the same starting guess before each one: every tile then sees exactly the same animal poses.
    struct HeadGuess { std::vector<glm::vec3> head; std::vector<char> valid; };
    HeadGuess saveHeadGuess() const;
    void restoreHeadGuess(const HeadGuess& g);
    bool debugBindPose = false;
private:
    void spawnAll();
    void spawnSafari();   // elephants, lions, zebras: placed after everything else, from their own generator
    Animal& spawn(const char* species, glm::vec2 at);
    void updateAnimal(Animal& a, int idx, const PlayerInfo& p, float dt);
    void setBehaviour(Animal& a, Behaviour b, float duration);
    // A flyer's take-off: picks a landing place (flock members share one) and starts the climb.
    void beginFlight(Animal& a, int idx, glm::vec2 toPlayerDir);
    // A point 12-25 m away from the intruder in the species' own ground (shallows for a heron, open water for a duck); false if none.
    bool withdrawGoal(Animal& a, glm::vec2 toPlayerDir, glm::vec2& out);
    // accel > 0 overrides the default acceleration (m/s2); turnRate > 0 overrides the default turning rate (rad/s).
    void moveToward(Animal& a, glm::vec2 goal, float speed, float dt, bool avoidWater, float accel = 0.f, float turnRate = 0.f);
    glm::vec2 pickWanderTarget(Animal& a, float radius);
    bool shoreTarget(Animal& a, float radius, glm::vec2& out);   // a place at the water's edge within reach, for an elephant to drink
    void playLocomotion(Animal& a, int clip, float speed);
    world::World* world_ = nullptr;
    assets::AssetCache* assets_ = nullptr;
    std::vector<Species> species_;
    std::vector<Animal> animals_;
    std::vector<glm::mat4> palette_;
    std::vector<render::AnimalDraw> draws_;
    uint64_t seed_ = 0;
    glm::vec3 playerPos_{0};
};

}  // namespace wl::wildlife
