#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/RegisterTypes.h>
#include <map>
#include <unordered_map>
#include "core/log.h"
#include "physics/physics.h"

namespace zino {
namespace {
JPH::Vec3 J(Vec3 v) { return {v.x, v.y, v.z}; }
JPH::Quat J(Quat q) { q = normalize(q); return {q.x, q.y, q.z, q.w}; }
Vec3 Z(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
Quat Z(JPH::Quat q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

enum Layer : JPH::ObjectLayer { L_STATIC, L_MOVING, L_CHARACTER, L_SENSOR };
struct BroadPhase final : JPH::BroadPhaseLayerInterface {
  JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
  JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override { return JPH::BroadPhaseLayer(l == L_STATIC ? 0 : 1); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return ""; }
#endif
};
struct VsBroad final : JPH::ObjectVsBroadPhaseLayerFilter {
  bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { return (a != L_STATIC && a != L_SENSOR) || b != JPH::BroadPhaseLayer(0); }
};
struct Pairs final : JPH::ObjectLayerPairFilter {
  bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
    if (a == L_SENSOR || b == L_SENSOR) { auto o = a == L_SENSOR ? b : a; return o == L_MOVING || o == L_CHARACTER; }
    return a != L_STATIC || b != L_STATIC;
  }
};
void globalInit() {
  static bool done = false;
  if (done) return;
  done = true;
  JPH::RegisterDefaultAllocator();
  JPH::Factory::sInstance = new JPH::Factory();
  JPH::RegisterTypes();
}
}  // namespace

struct Physics::Impl final : JPH::ContactListener, JPH::CharacterContactListener {
  BroadPhase bp;
  VsBroad vb;
  Pairs lp;
  JPH::PhysicsSystem sys;
  std::unique_ptr<JPH::TempAllocator> temp;
  JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
  std::vector<JPH::BodyID> bodies;
  std::vector<int> freeBodies;
  std::vector<JPH::Ref<JPH::CharacterVirtual>> chars;
  struct Car { JPH::Ref<JPH::VehicleConstraint> c; JPH::Ref<JPH::VehicleCollisionTester> tester; JPH::BodyID body; float prev = 1; };
  std::vector<std::unique_ptr<Car>> cars;
  std::unordered_map<JPH::uint32, uint32_t> owner;  // body -> entity, still valid while removal events arrive
  std::map<std::pair<uint32_t, uint32_t>, int> touching;
  std::vector<ContactEvent> events;
  Vec3 gravity{0, -20, 0};

  JPH::BodyInterface& bi() { return sys.GetBodyInterfaceNoLock(); }
  const JPH::BodyInterface& bi() const { return sys.GetBodyInterfaceNoLock(); }
  uint32_t who(JPH::BodyID id) const { auto it = owner.find(id.GetIndexAndSequenceNumber()); return it == owner.end() ? 0 : it->second; }
  void begin(uint32_t a, uint32_t b, bool sensor, Vec3 p, float speed) {
    if (!a || !b || a == b) return;
    if (a > b) std::swap(a, b);
    if (touching[{a, b}]++ == 0) events.push_back({a, b, true, sensor, p, speed});
  }
  void end(uint32_t a, uint32_t b) {
    if (!a || !b) return;
    if (a > b) std::swap(a, b);
    auto it = touching.find({a, b});
    if (it != touching.end() && --it->second <= 0) { touching.erase(it); events.push_back({a, b, false, false, {}, 0}); }
  }
  void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override {
    if (a.GetObjectLayer() == L_CHARACTER || b.GetObjectLayer() == L_CHARACTER) return;  // reported by the character itself
    JPH::RVec3 p = m.GetWorldSpaceContactPointOn1(0);
    float v = std::fabs((a.GetPointVelocity(p) - b.GetPointVelocity(p)).Dot(m.mWorldSpaceNormal));
    begin(who(a.GetID()), who(b.GetID()), a.IsSensor() || b.IsSensor(), Z(JPH::Vec3(p)), v);
  }
  void OnContactRemoved(const JPH::SubShapeIDPair& p) override { if (!isChar(p.GetBody1ID()) && !isChar(p.GetBody2ID())) end(who(p.GetBody1ID()), who(p.GetBody2ID())); }
  bool isChar(JPH::BodyID id) const { for (auto& c : chars) if (c && c->GetInnerBodyID() == id) return true; return false; }
  void OnContactAdded(const JPH::CharacterVirtual* c, const JPH::BodyID& id, const JPH::SubShapeID&, JPH::RVec3Arg p, JPH::Vec3Arg n, JPH::CharacterContactSettings&) override {
    begin(uint32_t(c->GetUserData()), who(id), bi().IsSensor(id), Z(JPH::Vec3(p)), std::fabs(c->GetLinearVelocity().Dot(n)));
  }
  void OnContactRemoved(const JPH::CharacterVirtual* c, const JPH::BodyID& id, const JPH::SubShapeID&) override { end(uint32_t(c->GetUserData()), who(id)); }
  bool ok(int h) const { return h >= 0 && h < int(bodies.size()) && !bodies[h].IsInvalid(); }
};

Physics::Physics() {
  globalInit();
  d = std::make_unique<Impl>();
  d->temp = std::make_unique<JPH::TempAllocatorImplWithMallocFallback>(8 * 1024 * 1024);
  d->sys.Init(8192, 0, 16384, 8192, d->bp, d->vb, d->lp);
  d->sys.SetContactListener(d.get());
  setGravity(d->gravity);
}
Physics::~Physics() {
  for (size_t i = 0; i < d->cars.size(); i++) removeVehicle(int(i));
  d->chars.clear();
  for (size_t i = 0; i < d->bodies.size(); i++) removeBody(int(i));
}
void Physics::setGravity(Vec3 g) { d->gravity = g; d->sys.SetGravity(J(g)); }
void Physics::step(float dt) { d->sys.Update(dt, 1, d->temp.get(), &d->jobs); }
std::vector<ContactEvent> Physics::takeEvents() { return std::exchange(d->events, {}); }

int Physics::addBody(const BodyDesc& b) {
  using namespace JPH;
  RefConst<JPH::Shape> shape;
  Shape::ShapeResult res;
  auto bad = [&](const char* why) { logWarn("Collision shape for object %u couldn't be built: %s", b.entity, why); return -1; };
  float r = std::max(b.half.x, 0.01f), hy = std::max(b.half.y, 0.01f);
  BodyDesc::Shape kind = b.shape;
  switch (kind) {
    case BodyDesc::Box: {
      JPH::Vec3 h = JPH::Vec3::sMax(J(b.half), JPH::Vec3::sReplicate(0.01f));
      shape = new BoxShape(h, std::min(0.05f, h.ReduceMin() * 0.4f));
      break;
    }
    case BodyDesc::Sphere: shape = new SphereShape(r); break;
    case BodyDesc::Capsule: if (hy - r > 0.001f) shape = new CapsuleShape(hy - r, r); else shape = new SphereShape(r); break;
    case BodyDesc::Cylinder: shape = new CylinderShape(hy, r, std::min(0.04f, std::min(hy, r) * 0.4f)); break;
    case BodyDesc::Convex: {
      Array<JPH::Vec3> p;
      for (auto& v : b.points) p.push_back(J(v));
      res = ConvexHullShapeSettings(p, 0.02f).Create();
      if (res.HasError()) return bad(res.GetError().c_str());
      shape = res.Get();
      break;
    }
    case BodyDesc::Mesh: {
      VertexList v;
      IndexedTriangleList t;
      for (auto& p : b.points) v.push_back(Float3(p.x, p.y, p.z));
      for (size_t i = 0; i + 2 < b.tris.size(); i += 3) t.push_back(IndexedTriangle(b.tris[i], b.tris[i + 1], b.tris[i + 2]));
      if (t.empty()) return bad("it has no triangles");
      res = MeshShapeSettings(std::move(v), std::move(t)).Create();
      if (res.HasError()) return bad(res.GetError().c_str());
      shape = res.Get();
      break;
    }
    case BodyDesc::HeightField: {
      float s = float(b.samples - 1);
      HeightFieldShapeSettings hs(b.heights, JPH::Vec3(-b.fieldSize.x / 2, 0, -b.fieldSize.z / 2), JPH::Vec3(b.fieldSize.x / s, 1, b.fieldSize.z / s), uint32(b.samples));
      res = hs.Create();
      if (res.HasError()) return bad(res.GetError().c_str());
      shape = res.Get();
      break;
    }
  }
  if (length(b.offset) > 1e-4f) shape = new RotatedTranslatedShape(J(b.offset), JPH::Quat::sIdentity(), shape);
  bool onlyStatic = kind == BodyDesc::Mesh || kind == BodyDesc::HeightField;
  EMotionType mt = b.motion == BodyDesc::Dynamic && !onlyStatic ? EMotionType::Dynamic : b.motion == BodyDesc::Kinematic ? EMotionType::Kinematic : EMotionType::Static;
  if (b.sensor && mt == EMotionType::Static) mt = EMotionType::Kinematic;  // moving sensors still trigger
  BodyCreationSettings c(shape, RVec3(J(b.pos)), J(b.rot), mt, b.sensor ? ObjectLayer(L_SENSOR) : mt == EMotionType::Static ? ObjectLayer(L_STATIC) : ObjectLayer(L_MOVING));
  c.mFriction = b.friction;
  c.mRestitution = saturate(b.bounce);
  c.mGravityFactor = b.gravity;
  c.mLinearDamping = b.damping;
  c.mAngularDamping = b.spinDamping;
  c.mIsSensor = b.sensor;
  c.mAllowSleeping = !b.sensor;
  if (b.sensor) c.mCollideKinematicVsNonDynamic = true;
  if (b.fast) c.mMotionQuality = EMotionQuality::LinearCast;
  if (b.lockRotation) c.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | (b.flat ? EAllowedDOFs::None : EAllowedDOFs::TranslationZ);
  else if (b.flat) c.mAllowedDOFs = EAllowedDOFs::Plane2D;
  if (mt == EMotionType::Dynamic) {
    float volume = shape->GetVolume(), m = b.mass > 0 ? b.mass : clamp(volume * 250.f, 0.05f, 50000.f);
    c.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    c.mMassPropertiesOverride.mMass = m;
  }
  Body* body = d->bi().CreateBody(c);
  if (!body) return bad("too many objects");
  d->owner[body->GetID().GetIndexAndSequenceNumber()] = b.entity;
  d->bi().AddBody(body->GetID(), mt == EMotionType::Static ? EActivation::DontActivate : EActivation::Activate);
  int h;
  if (!d->freeBodies.empty()) { h = d->freeBodies.back(); d->freeBodies.pop_back(); d->bodies[h] = body->GetID(); }
  else { h = int(d->bodies.size()); d->bodies.push_back(body->GetID()); }
  return h;
}
void Physics::removeBody(int h) {
  if (!d->ok(h)) return;
  JPH::BodyID id = d->bodies[h];
  uint32_t e = d->who(id);
  // wake whatever rested on it
  JPH::AABox box = d->bi().GetTransformedShape(id).GetWorldSpaceBounds();
  box.ExpandBy(JPH::Vec3::sReplicate(0.1f));
  d->bi().ActivateBodiesInAABox(box, d->sys.GetDefaultBroadPhaseLayerFilter(L_MOVING), d->sys.GetDefaultLayerFilter(L_MOVING));
  d->bi().RemoveBody(id);
  d->bi().DestroyBody(id);
  for (auto it = d->touching.begin(); it != d->touching.end();) it = it->first.first == e || it->first.second == e ? d->touching.erase(it) : std::next(it);
  d->owner.erase(id.GetIndexAndSequenceNumber());
  d->bodies[h] = JPH::BodyID();
  d->freeBodies.push_back(h);
}
void Physics::transform(int h, Vec3& p, Quat& r) const {
  if (!d->ok(h)) return;
  JPH::RVec3 jp;
  JPH::Quat jr;
  d->bi().GetPositionAndRotation(d->bodies[h], jp, jr);
  p = Z(JPH::Vec3(jp));
  r = Z(jr);
}
void Physics::setTransform(int h, Vec3 p, Quat r) { if (d->ok(h) && finite(p)) d->bi().SetPositionAndRotation(d->bodies[h], JPH::RVec3(J(p)), J(r), JPH::EActivation::Activate); }
void Physics::moveTo(int h, Vec3 p, Quat r, float dt) { if (d->ok(h) && finite(p)) d->bi().MoveKinematic(d->bodies[h], JPH::RVec3(J(p)), J(r), dt); }
Vec3 Physics::velocity(int h) const { return d->ok(h) ? Z(d->bi().GetLinearVelocity(d->bodies[h])) : Vec3(); }
Vec3 Physics::spin(int h) const { return d->ok(h) ? Z(d->bi().GetAngularVelocity(d->bodies[h])) : Vec3(); }
static bool moves(JPH::BodyInterface& b, JPH::BodyID id) { return b.GetMotionType(id) != JPH::EMotionType::Static; }
void Physics::setVelocity(int h, Vec3 v) { if (d->ok(h) && finite(v) && moves(d->bi(), d->bodies[h])) d->bi().SetLinearVelocity(d->bodies[h], J(v)); }
void Physics::setSpin(int h, Vec3 v) { if (d->ok(h) && finite(v) && moves(d->bi(), d->bodies[h])) d->bi().SetAngularVelocity(d->bodies[h], J(v)); }
static bool isDynamic(JPH::BodyInterface& b, JPH::BodyID id) { return b.GetMotionType(id) == JPH::EMotionType::Dynamic; }
void Physics::impulse(int h, Vec3 v) { if (d->ok(h) && finite(v) && isDynamic(d->bi(), d->bodies[h])) d->bi().AddImpulse(d->bodies[h], J(v)); }
void Physics::force(int h, Vec3 v) { if (d->ok(h) && finite(v) && isDynamic(d->bi(), d->bodies[h])) d->bi().AddForce(d->bodies[h], J(v)); }
float Physics::mass(int h) const {
  if (!d->ok(h)) return 0;
  JPH::BodyLockRead l(d->sys.GetBodyLockInterfaceNoLock(), d->bodies[h]);
  if (!l.Succeeded() || !l.GetBody().IsDynamic()) return 0;
  float inv = l.GetBody().GetMotionProperties()->GetInverseMass();
  return inv > 0 ? 1 / inv : 0;
}
void Physics::setGravityScale(int h, float g) { if (d->ok(h) && moves(d->bi(), d->bodies[h])) d->bi().SetGravityFactor(d->bodies[h], g); }
bool Physics::sleeping(int h) const { return d->ok(h) && !d->bi().IsActive(d->bodies[h]); }
int Physics::bodyCount() const { return int(d->bodies.size() - d->freeBodies.size()); }

void Physics::buoyancy(const AABB& a, float level, float dt) {
  JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
  d->sys.GetBroadPhaseQuery().CollideAABox(JPH::AABox(J(a.lo), J(a.hi)), hits, JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(1)), JPH::SpecifiedObjectLayerFilter(L_MOVING));
  for (auto id : hits.mHits) {
    JPH::BodyLockWrite l(d->sys.GetBodyLockInterfaceNoLock(), id);
    if (!l.Succeeded() || !l.GetBody().IsDynamic() || !l.GetBody().IsActive()) continue;
    JPH::Body& b = l.GetBody();
    float mass = 1.f / std::max(1e-6f, b.GetMotionProperties()->GetInverseMass()), vol = std::max(b.GetShape()->GetVolume(), 1e-4f);
    float buoy = clamp(1000.f / (mass / vol), 0.05f, 3.f);  // real water density
    b.ApplyBuoyancyImpulse(JPH::RVec3(b.GetCenterOfMassPosition().GetX(), level, b.GetCenterOfMassPosition().GetZ()), JPH::Vec3::sAxisY(), buoy, 0.6f, 0.4f, JPH::Vec3::sZero(), d->sys.GetGravity(), dt);
  }
}
void Physics::explode(Vec3 at, float radius, float strength) {
  JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
  d->sys.GetBroadPhaseQuery().CollideSphere(J(at), radius, hits, JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(1)), JPH::SpecifiedObjectLayerFilter(L_MOVING));
  for (auto id : hits.mHits) {
    if (!isDynamic(d->bi(), id)) continue;
    Vec3 p = Z(JPH::Vec3(d->bi().GetCenterOfMassPosition(id))), v = p - at;
    float dist = length(v), k = saturate(1 - dist / radius);
    Vec3 dir = normalize(v + Vec3(0, 0.5f * radius * 0.4f, 0));
    d->bi().AddLinearAndAngularVelocity(id, J(dir * (strength * k)), JPH::Vec3(dir.z, 0, -dir.x) * (strength * k * 0.4f));
  }
}

// ---------------------------------------------------------------- characters
int Physics::addCharacter(Vec3 pos, float height, float radius, uint32_t entity) {
  using namespace JPH;
  float hh = std::max(height * 0.5f - radius, 0.02f);
  RefConst<Shape> shape = new RotatedTranslatedShape(JPH::Vec3(0, hh + radius, 0), JPH::Quat::sIdentity(), new CapsuleShape(hh, radius));
  CharacterVirtualSettings s;
  s.mShape = shape;
  s.mInnerBodyShape = shape;
  s.mInnerBodyLayer = L_CHARACTER;
  s.mMaxSlopeAngle = DegreesToRadians(50);
  s.mMaxStrength = 260;
  s.mMass = 70;
  s.mPenetrationRecoverySpeed = 0.8f;
  s.mSupportingVolume = Plane(JPH::Vec3::sAxisY(), -radius);
  Ref<CharacterVirtual> c = new CharacterVirtual(&s, RVec3(J(pos)), JPH::Quat::sIdentity(), entity, &d->sys);
  c->SetListener(d.get());
  d->owner[c->GetInnerBodyID().GetIndexAndSequenceNumber()] = entity;
  for (size_t i = 0; i < d->chars.size(); i++) if (!d->chars[i]) { d->chars[i] = c; return int(i); }
  d->chars.push_back(c);
  return int(d->chars.size() - 1);
}
void Physics::removeCharacter(int c) {
  if (c < 0 || c >= int(d->chars.size()) || !d->chars[c]) return;
  uint32_t e = uint32_t(d->chars[c]->GetUserData());
  for (auto it = d->touching.begin(); it != d->touching.end();) it = it->first.first == e || it->first.second == e ? d->touching.erase(it) : std::next(it);
  d->chars[c]->SetListener(nullptr);
  d->chars[c] = nullptr;
}
void Physics::moveCharacter(int c, Vec3 v, float dt, bool stick) {
  auto& ch = d->chars[c];
  ch->SetLinearVelocity(J(v));
  JPH::CharacterVirtual::ExtendedUpdateSettings s;
  s.mWalkStairsStepUp = JPH::Vec3(0, 0.42f, 0);
  s.mStickToFloorStepDown = stick ? JPH::Vec3(0, -0.45f, 0) : JPH::Vec3::sZero();
  ch->ExtendedUpdate(dt, J(d->gravity), s, d->sys.GetDefaultBroadPhaseLayerFilter(L_CHARACTER), d->sys.GetDefaultLayerFilter(L_CHARACTER), {}, {}, *d->temp);
}
Vec3 Physics::characterPos(int c) const { return Z(JPH::Vec3(d->chars[c]->GetPosition())); }
Vec3 Physics::characterVelocity(int c) const { return Z(d->chars[c]->GetLinearVelocity()); }
void Physics::setCharacterPos(int c, Vec3 p) {
  if (!finite(p)) return;
  d->chars[c]->SetPosition(JPH::RVec3(J(p)));
  d->chars[c]->RefreshContacts(d->sys.GetDefaultBroadPhaseLayerFilter(L_CHARACTER), d->sys.GetDefaultLayerFilter(L_CHARACTER), {}, {}, *d->temp);
}
bool Physics::onGround(int c, Vec3* gv, Vec3* n) const {
  auto& ch = d->chars[c];
  ch->UpdateGroundVelocity();
  if (gv) *gv = Z(ch->GetGroundVelocity());
  if (n) *n = Z(ch->GetGroundNormal());
  return ch->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

// ---------------------------------------------------------------- vehicles
int Physics::addVehicle(const VehicleDesc& v) {
  using namespace JPH;
  if (!d->ok(v.body)) return -1;
  JPH::Vec3 half = J(v.half);
  float x = half.GetX() * 0.92f, z = half.GetZ() * 0.64f;
  VehicleConstraintSettings vs;
  vs.mUp = JPH::Vec3::sAxisY();
  vs.mForward = -JPH::Vec3::sAxisZ();
  vs.mMaxPitchRollAngle = DegreesToRadians(60);
  for (int i = 0; i < 4; i++) {  // front left, front right, rear left, rear right
    auto* w = new WheelSettingsWV;
    bool front = i < 2;
    w->mPosition = JPH::Vec3(i & 1 ? x : -x, -half.GetY() * 0.55f, front ? -z : z);
    w->mWheelForward = -JPH::Vec3::sAxisZ();
    w->mSuspensionMinLength = 0.12f;
    w->mSuspensionMaxLength = 0.38f;
    w->mSuspensionSpring.mFrequency = 1.9f;
    w->mSuspensionSpring.mDamping = 0.6f;
    w->mMaxSteerAngle = front ? DegreesToRadians(v.steer) : 0;
    w->mMaxHandBrakeTorque = front ? 0.f : 4500.f;
    w->mRadius = v.wheelRadius;
    w->mWidth = v.wheelWidth;
    for (auto& p : w->mLongitudinalFriction.mPoints) p.mY *= v.grip;
    for (auto& p : w->mLateralFriction.mPoints) p.mY *= v.grip;
    vs.mWheels.push_back(w);
  }
  auto* c = new WheeledVehicleControllerSettings;
  vs.mController = c;
  c->mEngine.mMaxTorque = v.power;
  c->mEngine.mMaxRPM = v.topRpm;
  c->mDifferentials.resize(2);
  for (int i = 0; i < 2; i++) { c->mDifferentials[i].mLeftWheel = i * 2; c->mDifferentials[i].mRightWheel = i * 2 + 1; c->mDifferentials[i].mEngineTorqueRatio = 0.5f; }
  vs.mAntiRollBars.resize(2);
  for (int i = 0; i < 2; i++) { vs.mAntiRollBars[i].mLeftWheel = i * 2; vs.mAntiRollBars[i].mRightWheel = i * 2 + 1; }
  BodyLockWrite l(d->sys.GetBodyLockInterfaceNoLock(), d->bodies[v.body]);
  if (!l.Succeeded()) return -1;
  auto car = std::make_unique<Impl::Car>();
  car->body = d->bodies[v.body];
  car->c = new VehicleConstraint(l.GetBody(), vs);
  car->tester = new VehicleCollisionTesterCastCylinder(L_MOVING, 0.05f);
  car->c->SetVehicleCollisionTester(car->tester);
  static_cast<WheeledVehicleController*>(car->c->GetController())->SetTireMaxImpulseCallback([](uint, float& lo, float& la, float si, float fl, float fa, float, float, float) { lo = 10 * fl * si; la = fa * si; });
  d->sys.AddConstraint(car->c);
  d->sys.AddStepListener(car->c);
  d->cars.push_back(std::move(car));
  return int(d->cars.size() - 1);
}
void Physics::removeVehicle(int v) {
  if (v < 0 || v >= int(d->cars.size()) || !d->cars[v]) return;
  d->sys.RemoveStepListener(d->cars[v]->c);
  d->sys.RemoveConstraint(d->cars[v]->c);
  d->cars[v].reset();
}
void Physics::drive(int v, float gas, float steer, float brake, float hand) {
  if (v < 0 || !d->cars[v]) return;
  auto& c = *d->cars[v];
  // pressing the opposite direction brakes first, then reverses
  JPH::Vec3 lv = d->bi().GetRotation(c.body).Conjugated() * d->bi().GetLinearVelocity(c.body);
  float fwd = -lv.GetZ();
  if (gas * c.prev < 0) { if (gas > 0 ? fwd < -0.3f : fwd > 0.3f) { brake = 1; gas = 0; } else c.prev = gas; }
  if (std::fabs(gas) + std::fabs(steer) + brake + hand > 0) d->bi().ActivateBody(c.body);
  float k = 1.f / (1.f + std::max(0.f, std::fabs(fwd) - 6.f) * 0.045f);  // calmer steering at speed
  static_cast<JPH::WheeledVehicleController*>(c.c->GetController())->SetDriverInput(gas, steer * k, brake, hand);
}
void Physics::wheel(int v, int i, Vec3& p, Quat& r, bool& contact, float& slip) const {
  if (v < 0 || !d->cars[v]) return;
  JPH::RMat44 m = d->cars[v]->c->GetWheelWorldTransform(JPH::uint(i), JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
  p = Z(JPH::Vec3(m.GetTranslation()));
  r = Z(m.GetQuaternion());
  auto* w = static_cast<const JPH::WheelWV*>(d->cars[v]->c->GetWheel(JPH::uint(i)));
  contact = w->HasContact();
  slip = std::max(std::fabs(w->mLongitudinalSlip) * 0.5f, std::fabs(w->mLateralSlip) * 2);
}
float Physics::rpm(int v) const { return v < 0 || !d->cars[v] ? 0 : static_cast<const JPH::WheeledVehicleController*>(d->cars[v]->c->GetController())->GetEngine().GetCurrentRPM(); }

// ---------------------------------------------------------------- queries
bool Physics::raycast(Vec3 from, Vec3 dir, float maxDist, RayHit& out, uint32_t ignore, bool sensors) const {
  dir = normalize(dir);
  if (!finite(from) || length(dir) < 0.5f) return false;
  struct Skip final : JPH::BodyFilter {
    const Impl* d; uint32_t e; bool sens;
    bool ShouldCollide(const JPH::BodyID& id) const override { return d->who(id) != e || e == 0; }
    bool ShouldCollideLocked(const JPH::Body& b) const override { return sens || !b.IsSensor(); }
  } f;
  f.d = d.get();
  f.e = ignore;
  f.sens = sensors;
  JPH::RRayCast ray{JPH::RVec3(J(from)), J(dir * maxDist)};
  JPH::RayCastResult hit;
  if (!d->sys.GetNarrowPhaseQueryNoLock().CastRay(ray, hit, {}, {}, f)) return false;
  JPH::RVec3 p = ray.GetPointOnRay(hit.mFraction);
  out.pos = Z(JPH::Vec3(p));
  out.dist = hit.mFraction * maxDist;
  out.entity = d->who(hit.mBodyID);
  out.normal = Z(d->bi().GetTransformedShape(hit.mBodyID).GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, p));
  return true;
}
std::vector<uint32_t> Physics::overlap(Vec3 at, float radius) const {
  JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
  d->sys.GetBroadPhaseQuery().CollideSphere(J(at), radius, hits);
  std::vector<uint32_t> r;
  for (auto id : hits.mHits) if (uint32_t e = d->who(id)) r.push_back(e);
  std::sort(r.begin(), r.end());
  r.erase(std::unique(r.begin(), r.end()), r.end());
  return r;
}
}  // namespace zino
