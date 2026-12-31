#include "FallenCogs.hpp"
#include "Game.hpp"
#include "GameEvents.hpp"
#include "RaceReplay.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <thread>
#include <vector>

using namespace engine;
using namespace clockwork;
namespace {
int failures=0;
void Check(bool ok,const char *name) { std::printf("%s %s\n",ok?"PASS":"FAIL",name); if(!ok) ++failures; }
bool Near(float a,float b) { return std::fabs(a-b)<0.02f; }
void MoveTo(GameObject &p,float x,float y=FLOOR_Y-60) {
    p.Get<Transform>()->position={x,y};
    p.Get<RigidBody>()->velocity={0,0};
    p.Get<RigidBody>()->ground=NO_OBJECT;
}
GameObject *Kind(World &w,const char *kind) {
    GameObject *found=nullptr;
    w.Each<Transform>([&](GameObject &o,Transform &) { if(!found&&o.Kind()==kind) found=&o; });
    return found;
}
void EarnCheckpoint(World &w,GameObject &p,int order) {
    w.Each<Checkpoint,Transform>([&](GameObject &,Checkpoint &cp,Transform &t) { if(cp.order==order) MoveTo(p,t.Left()+40); });
    ResolveCourse(w);
}
// Leaves the runner flush under the first ledge, as physics does after a rising hit.
GameObject &UnderLedge(World &w,GameObject &p) {
    auto &ledge=*Kind(w,"platform"); const auto &lt=*ledge.Get<Transform>();
    MoveTo(p,lt.Center().x-22,lt.Bottom()); p.Get<RigidBody>()->grounded=false;
    return ledge;
}
// Stands the runner at x on a surface whose top is `top`, then jumps holding `dir`
// for `hold` seconds, with real physics. Returns what it lands on.
ObjectId Hop(World &w,GameObject &p,float x,float top,float hold,uint32_t dir=InputState::Right) {
    auto &k=*p.Get<Knockback>(); k.remaining=k.cooldown=0;
    auto &in=*p.Get<InputState>(); auto &body=*p.Get<RigidBody>();
    double clock=0; MoveTo(p,x,top-60); in.buttons=0;
    for(int i=0;i<4;++i) Step(w,1.0f/120,clock);
    for(int i=0;i<240;++i) {
        in.buttons=(i==0?InputState::Jump:0u)|(i<hold*120?dir:0u);
        Step(w,1.0f/120,clock);
        if(i>4&&body.grounded) return body.ground;
    }
    return NO_OBJECT;
}
// Whether a sideways jump from the floor lands on the ledge, taking off 100-200px short
// of its near edge as a player would.
bool LandsOn(World &w,GameObject &p,const GameObject &ledge,uint32_t dir) {
    const auto &lt=*ledge.Get<Transform>();
    for(float gap:{100.0f,150.0f,200.0f}) {
        const float x=dir==InputState::Right?lt.Left()-gap-RUNNER_WIDTH:lt.Right()+gap;
        for(int i=0;i<=18;++i) if(Hop(w,p,x,FLOOR_Y,i/30.0f,dir)==ledge.Id()) return true;
    }
    return false;
}
// Opens a potion platform and stands the runner on it, touching the potion.
void Drink(World &w,GameObject &p,GameObject &platform) {
    platform.Get<PotionPlatform>()->opened=true;
    const auto &lt=*platform.Get<Transform>();
    MoveTo(p,PotionArea(lt).Left(),lt.Top()-60); ResolveCourse(w);
}
std::vector<GameObject *> PotionPlatforms(World &w) {
    std::vector<GameObject *> found; w.Each<PotionPlatform>([&](GameObject &o,PotionPlatform &) { found.push_back(&o); });
    return found;
}
}
int main() {
    RegisterComponents();
    World w; BuildCourse(w);
    auto &a=AddPlayer(w,0),&b=AddPlayer(w,1);
    auto &ra=*a.Get<Racer>(); auto &rb=*b.Get<Racer>();
    ra.countdown=rb.countdown=0;
    int spawns=0,hidden=0,movers=0,patterns=0,platforms=0;
    w.Each<SpawnPoint>([&](GameObject &o,SpawnPoint &) { ++spawns; if(!o.Has<Renderable>()) ++hidden; });
    w.Each<PathMover>([&](GameObject &o,PathMover &p) {
        if(o.Kind()!="mover") return;
        ++movers; patterns|=p.pattern==PathMover::Pattern::Circular?4:p.offset.y!=0?2:1;
    });
    w.Each<Transform>([&](GameObject &o,Transform &) { if(o.Kind()=="platform") ++platforms; });
    Check(spawns==7&&hidden==7,"multiple spawn points are hidden engine objects");
    Check(movers==5&&patterns==7&&platforms>=3,"course has static platforms and horizontal, vertical, circular movers");
    Check(!Kind(w,"death-zone")->Has<Renderable>(),"pit death zone is hidden");

    bool riding=true;
    for(int selected=0;selected<5;++selected) {
        World ride; BuildCourse(ride); auto &rider=AddPlayer(ride,0); rider.Get<Racer>()->countdown=0;
        GameObject *platform=nullptr; int index=0;
        ride.Each<PathMover>([&](GameObject &o,PathMover &) { if(o.Kind()=="mover"&&index++==selected) platform=&o; });
        const auto &pt=*platform->Get<Transform>();
        MoveTo(rider,pt.Left()+60,pt.Top()-60);
        systems::StepPhysics(ride,1.0f/120,PhysicsSettings{},OwnedBy(0));
        double clock=0;
        for(int i=0;i<120;++i) Step(ride,1.0f/120,clock);
        riding=riding&&rider.Get<RigidBody>()->ground==platform->Id()&&
            Near(rider.Get<Transform>()->Left()-pt.Left(),60)&&Near(rider.Get<Transform>()->Bottom(),pt.Top());
    }
    Check(riding,"all five moving platforms carry a standing rider through real physics steps");
    {
        auto &camObject=w.Create("camera"); auto &cam=camObject.Add<Camera>();
        cam.view={1600,900}; cam.boundsMax={LEVEL_WIDTH,LEVEL_HEIGHT}; cam.target=a.Id();
        systems::AddScrollBoundaries(w,camObject.Id(),560);
        MoveTo(a,4000); systems::UpdateCameras(w);
        Check(cam.position.x>2000&&cam.position.x<4000,"engine scroll boundaries move the player's local camera");
        MoveTo(a,90); systems::UpdateCameras(w);
        Check(Near(cam.position.x,0),"camera returns to the start after a teleport");
    }

    EarnCheckpoint(w,a,1);
    Check(ra.checkpoint==1&&a.Get<Respawn>()->spawnIndex==101&&rb.checkpoint==0,"checkpoint belongs only to the player who reached it");
    EarnCheckpoint(w,a,2); EarnCheckpoint(w,a,1);
    Check(ra.checkpoint==2&&a.Get<Respawn>()->spawnIndex==102,"backtracking cannot replace a later checkpoint");
    const auto bPosition=b.Get<Transform>()->position;
    ra.elapsed=42;
    MoveTo(a,3500,1000); a.Get<RigidBody>()->velocity={400,900};
    ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==1&&Near(a.Get<Transform>()->Left(),3910)&&Near(a.Get<Transform>()->Bottom(),FLOOR_Y),"falling respawns at the latest checkpoint");
    Check(Near(a.Get<RigidBody>()->velocity.x,0)&&Near(a.Get<RigidBody>()->velocity.y,0)&&a.Get<RigidBody>()->ground==NO_OBJECT,"respawn clears velocity and platform attachment");
    Check(b.Get<Respawn>()->deaths==0&&Near(b.Get<Transform>()->Left(),bPosition.x)&&Near(ra.elapsed,42),"death preserves elapsed time and leaves other players alone");

    auto &saw=*Kind(w,"saw");
    ra.protection=0; MoveTo(a,saw.Get<Transform>()->Left()+15,saw.Get<Transform>()->Top());
    ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==2&&Near(a.Get<Transform>()->Left(),3910),"touching a saw uses the same checkpoint respawn");
    Transform corner(saw.Get<Transform>()->Left()-5,saw.Get<Transform>()->Top()-5,7,7);
    Check(!HitsHazard(corner,*saw.Get<Transform>(),*saw.Get<Hazard>()),"saw collision is circular, not its empty bounding-box corners");
    const auto &electric=*Kind(w,"electric")->Get<Transform>();
    ra.protection=0; MoveTo(a,electric.Left(),electric.Bottom()-60);
    UpdateHazards(w,1); ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==2,"electric barrier is passable while off");
    UpdateHazards(w,2.5); ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==2,"electric warning gives a safe advance signal");
    UpdateHazards(w,3); ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==3,"live electric barrier respawns its touching player");
    ResolveCourse(w);
    Check(a.Get<Respawn>()->deaths==3,"one hit cannot repeatedly kill the player at their safe spawn");

    for(int i=0;i<25;++i) { ra.protection=0; MoveTo(a,3500,1000); ResolveCourse(w); }
    Check(a.Get<Respawn>()->deaths==28&&!ra.finished,"respawns are unlimited");
    MoveTo(a,6200); ResolveCourse(w);
    Check(!ra.finished,"finish requires every checkpoint");
    EarnCheckpoint(w,a,3); MoveTo(a,6200); ResolveCourse(w);
    Check(ra.finished,"all checkpoints plus the finish completes the run");
    double seconds=0; const float finalTime=ra.elapsed,otherTime=rb.elapsed;
    Step(w,0.1f,seconds);
    Check(Near(ra.elapsed,finalTime)&&rb.elapsed>otherTime,"finished timer freezes while other racers continue");
    a.Get<InputState>()->buttons=RESTART; Step(w,0.1f,seconds);
    Check(!ra.finished&&ra.checkpoint==0&&a.Get<Respawn>()->deaths==0&&ra.countdown>2,"R starts only this player's new run");
    Step(w,0.1f,seconds);
    Check(ra.countdown<2.9f,"holding R does not restart every frame");

    {
        // Ledges are solid from below, using real physics steps: a straight-up jump bumps
        // the runner's head and shoves it down; getting on top takes a sideways jump.
        World arena; BuildCourse(arena);
        auto &p=AddPlayer(arena,0),&q=AddPlayer(arena,1);
        auto &rp=*p.Get<Racer>(); rp.countdown=q.Get<Racer>()->countdown=0;
        auto &in=*p.Get<InputState>(); auto &k=*p.Get<Knockback>(); auto &body=*p.Get<RigidBody>();
        auto &ledge=*Kind(arena,"platform"); const auto &lt=*ledge.Get<Transform>();
        double clock=0;
        rp.elapsed=12; rp.checkpoint=1; p.Get<Respawn>()->spawnIndex=101;
        rp.protection=1e6f; // a saw patrols nearby; this block tests ledges only
        MoveTo(p,lt.Center().x-22); in.buttons=0; Step(arena,0.05f,clock);
        const float start=p.Get<Transform>()->Left();
        bool bumped=false,below=true,landed=false,held=true; float shove=0,flash=0;
        for(int i=0;i<120;++i) {
            // Jump straight up, then hold Right from the moment of the bump.
            in.buttons=i==0?InputState::Jump:bumped?InputState::Right:0u;
            const float before=p.Get<Transform>()->Left();
            const bool wasStunned=k.remaining>0;
            Step(arena,1.0f/120,clock);
            if(!bumped&&k.remaining>0) { bumped=true; shove=body.velocity.y; flash=ledge.Get<Impact>()->amount; }
            // The timer ticks before input is read, so only a stun still running after
            // the step was in force for all of it.
            else if(wasStunned&&k.remaining>0) held=held&&Near(p.Get<Transform>()->Left(),before);
            below=below&&p.Get<Transform>()->Top()>=lt.Bottom()-0.01f;
            landed=landed||body.ground==ledge.Id();
        }
        Check(bumped&&shove>0&&flash>0&&below&&!landed,
              "jumping straight up under a ledge bumps the runner's head, shoves it down and pops the ledge");
        Check(held&&p.Get<Transform>()->Left()>start+30,"a head bump briefly ignores input, then control returns");
        Check(p.Get<Respawn>()->deaths==0&&rp.checkpoint==1&&rp.elapsed>12&&q.Get<Knockback>()->remaining==0,
              "a head bump is not a death: checkpoint and timer are kept and other runners are unaffected");
        Check(LandsOn(arena,p,ledge,InputState::Right)&&LandsOn(arena,p,ledge,InputState::Left),
              "a sideways jump lands on a ledge, going right or going left");

        Restart(arena,p); p.Get<Racer>()->countdown=0;
        UnderLedge(arena,p); ResolveCourse(arena);
        const bool bumpedAgain=k.remaining>0;
        MoveTo(p,1500,1000); ResolveCourse(arena);
        Check(bumpedAgain&&p.Get<Respawn>()->deaths==1&&k.remaining==0&&k.cooldown==0,"falling during a head bump still respawns and clears the push back");
        UnderLedge(arena,p); ResolveCourse(arena); Restart(arena,p);
        Check(k.remaining==0&&k.cooldown==0&&body.velocity.y==0,"restart clears the push back and its cooldown");
    }

    {
        // Potion platforms and the boost, with real physics steps.
        World course; BuildCourse(course);
        auto &scout=AddPlayer(course,0); scout.Get<Racer>()->countdown=0; scout.Get<Racer>()->protection=1e6f;
        const auto sealed=PotionPlatforms(course);
        bool reachable=sealed.size()==3;
        for(auto *o:sealed) reachable=reachable&&(LandsOn(course,scout,*o,InputState::Right)||LandsOn(course,scout,*o,InputState::Left));
        Check(reachable,"three potion platforms, each reachable with a jump from the floor");

        World arena; BuildCourse(arena);
        auto &p=AddPlayer(arena,0),&q=AddPlayer(arena,1);
        for(auto *o:{&p,&q}) { o->Get<Racer>()->countdown=0; o->Get<Racer>()->protection=1e6f; } // saws patrol nearby
        auto &in=*p.Get<InputState>(); auto &boost=*p.Get<Boost>(); auto &body=*p.Get<RigidBody>(); auto &pt=*p.Get<Transform>();
        const auto potions=PotionPlatforms(arena);
        const auto &lt=*potions[0]->Get<Transform>(); auto &state=*potions[0]->Get<PotionPlatform>();
        double clock=0; float since=0;
        auto run=[&](uint32_t buttons,float seconds) {
            in.buttons=buttons;
            for(int i=0;i<static_cast<int>(seconds*120+0.5f);++i) { Step(arena,1.0f/120,clock); since+=1.0f/120; }
        };
        MoveTo(p,lt.Center().x-22); run(0,0.05f);
        for(int i=0;i<90&&!state.opened;++i) run(i==0?InputState::Jump:0u,1.0f/120);
        Check(state.opened&&!state.taken&&boost.remaining==0,"bumping a potion platform from below opens it and reveals the potion");
        const Transform area=PotionArea(lt);
        MoveTo(p,area.Left()-50,lt.Top()-60); run(0,0.05f);
        for(int i=0;i<60&&!state.taken;++i) run(InputState::Right,1.0f/120);
        since=0;
        Check(state.taken&&boost.remaining>6.9f&&Near(pt.size.x,RUNNER_WIDTH*1.25f)&&Near(pt.size.y,RUNNER_HEIGHT*1.25f)&&Near(pt.Bottom(),lt.Top()),
              "touching the potion drinks it: the runner grows 1.25x about its feet");
        MoveTo(q,area.Left(),lt.Top()-60); ResolveCourse(arena);
        Check(q.Get<Boost>()->remaining==0,"each potion can be drunk only once");
        MoveTo(p,5600,FLOOR_Y-pt.size.y); run(0,0.05f);
        const float from=pt.Left(); run(InputState::Right,0.5f);
        const float groundSpeed=(pt.Left()-from)/0.5f;
        run(InputState::Right|InputState::Jump,0.1f);
        Check(std::fabs(groundSpeed-600)<5&&!body.grounded&&Near(body.velocity.x,400),
              "a boosted runner runs 1.5x on the ground, but jumps at normal speed");
        run(0,6.85f-since);
        const bool still=boost.remaining>0;
        run(0,0.3f);
        Check(still&&boost.remaining==0&&Near(pt.size.y,RUNNER_HEIGHT)&&Near(pt.Bottom(),FLOOR_Y)&&
              Near(p.Get<PlatformerController>()->moveSpeed,400),
              "the boost lasts 7 seconds, then the runner shrinks back about its feet to normal speed");
        Drink(arena,p,*potions[1]);
        const bool boosted=boost.remaining>0;
        MoveTo(p,1700,1000); ResolveCourse(arena);
        Check(boosted&&boost.remaining==0&&Near(pt.size.y,RUNNER_HEIGHT)&&p.Get<Respawn>()->deaths==1,"dying ends the boost");
        Drink(arena,p,*potions[2]);
        const bool again=boost.remaining>0;
        Restart(arena,p);
        Check(again&&boost.remaining==0&&Near(pt.size.y,RUNNER_HEIGHT),"restarting ends the boost");
    }
    {
        // Stomps: landing on a runner's head bounces the stomper and ends that runner's boost.
        World ring; BuildCourse(ring);
        auto &a=AddPlayer(ring,0),&b=AddPlayer(ring,1);
        for(auto *o:{&a,&b}) { o->Get<Racer>()->countdown=0; o->Get<Racer>()->protection=1e6f; }
        Drink(ring,b,*PotionPlatforms(ring)[0]);
        auto &bt=*b.Get<Transform>(); auto &bb=*b.Get<Boost>(); auto &fall=*a.Get<RigidBody>();
        double clock=0;
        MoveTo(b,1000,FLOOR_Y-bt.size.y); MoveTo(a,1000);
        for(int i=0;i<24;++i) Step(ring,1.0f/120,clock);
        Check(bb.remaining>0&&fall.velocity.y==0,"runners side by side on the ground pass through each other without a stomp");
        auto drop=[&] {
            MoveTo(a,bt.Left()+5,bt.Top()-100);
            for(int i=0;i<60;++i) { Step(ring,1.0f/120,clock); if(fall.velocity.y<0) return true; }
            return false;
        };
        const bool bounced=drop();
        Check(bounced&&bb.remaining==0&&bb.stomped>0&&Near(bt.size.y,RUNNER_HEIGHT)&&b.Get<Respawn>()->deaths==0,
              "landing on a boosted runner's head bounces the stomper off and ends the boost");
        Check(drop()&&b.Get<Respawn>()->deaths==0,"a stomp on a runner without a boost still bounces the stomper");
    }

    // Verify actual gameplay transitions travel through the engine's codecs.
    for(auto encoding:{Encoding::Text,Encoding::Binary}) for(bool delta:{false,true}) {
        World server; BuildCourse(server); auto &p=AddPlayer(server,0); p.Get<Racer>()->countdown=0;
        World client; SnapshotEncoder encoder({encoding,delta}); SnapshotDecoder decoder;
        bool ok=decoder.Apply(client,encoder.Encode(server,1)).ok;
        EarnCheckpoint(server,p,1); MoveTo(p,1500,1000); ResolveCourse(server); UpdateHazards(server,3.5);
        ok=ok&&decoder.Apply(client,encoder.Encode(server,2)).ok;
        auto *copy=client.Find(p.Id());
        ok=ok&&copy&&copy->Get<Respawn>()->deaths==1&&copy->Get<Racer>()->checkpoint==1&&Near(copy->Get<Transform>()->Left(),2070);
        auto *barrier=Kind(client,"electric");
        ok=ok&&barrier&&barrier->Get<Hazard>()->phase==Hazard::Phase::Active;
        UpdateHazards(server,5.5);
        ok=ok&&decoder.Apply(client,encoder.Encode(server,3)).ok;
        ok=ok&&barrier->Get<Hazard>()->phase==Hazard::Phase::Off;
        auto &ledge=UnderLedge(server,p); ResolveCourse(server);
        ok=ok&&decoder.Apply(client,encoder.Encode(server,4)).ok;
        ok=ok&&copy->Get<Knockback>()->remaining>0&&copy->Get<RigidBody>()->velocity.y>0&&
            client.Find(ledge.Id())->Get<Impact>()->amount>0&&copy->Get<Respawn>()->deaths==1;
        double simTime=5.5;
        Step(server,0.3f,simTime);
        ok=ok&&decoder.Apply(client,encoder.Encode(server,5)).ok;
        ok=ok&&copy->Get<Knockback>()->remaining==0&&client.Find(ledge.Id())->Get<Impact>()->amount==0;
        auto &potion=*PotionPlatforms(server)[0];
        Drink(server,p,potion);
        ok=ok&&decoder.Apply(client,encoder.Encode(server,6)).ok;
        const auto *seen=client.Find(potion.Id())->Get<PotionPlatform>();
        ok=ok&&seen->opened&&seen->taken&&copy->Get<Boost>()->remaining>0&&Near(copy->Get<Transform>()->size.y,RUNNER_HEIGHT*1.25f);
        char label[150]; std::snprintf(label,sizeof label,"%s %s snapshots carry checkpoints, deaths, hazards, head bumps, potions and boosts",EncodingName(encoding),delta?"delta":"full");
        Check(ok,label);
    }

    // Four independent endpoint worlds exchange real engine messages without
    // sockets. This remains runnable when an execution sandbox forbids TCP.
    for(auto encoding:{Encoding::Text,Encoding::Binary}) for(bool delta:{false,true}) {
        World server; BuildCourse(server);
        const auto options=[&] { auto o=NetworkOptions(); o.encoding=encoding; o.delta=delta; return o; }();
        SnapshotEncoder down(options.Downstream()); SnapshotDecoder inbox;
        std::vector<std::unique_ptr<World>> clients;
        std::vector<std::unique_ptr<SnapshotEncoder>> inputs;
        std::vector<std::unique_ptr<SnapshotDecoder>> receivers;
        for(int i=0;i<4;++i) {
            AddPlayer(server,i).Get<Racer>()->countdown=0;
            clients.push_back(std::make_unique<World>(1u<<30));
            inputs.push_back(std::make_unique<SnapshotEncoder>(options.Upward()));
            receivers.push_back(std::make_unique<SnapshotDecoder>());
        }
        bool ok=true;
        auto publish=[&](uint32_t tick) {
            const auto message=down.Encode(server,tick);
            for(int i=0;i<4;++i) { ok=receivers[i]->Apply(*clients[i],message).ok&&ok; clients[i]->Flush(); }
        };
        publish(1);
        double clock=0;
        for(uint32_t tick=2;tick<40;++tick) {
            for(int i=0;i<4;++i) {
                Player(*clients[i],i)->Get<InputState>()->buttons=i==0?InputState::Right:0;
                ApplyOptions apply; apply.source=i; apply.onlyOwner=i; apply.createMissing=false;
                ok=inbox.Apply(server,inputs[i]->Encode(*clients[i],tick,OwnedBy(i)),apply).ok&&ok;
            }
            Step(server,1.0f/120,clock); publish(tick);
        }
        ok=ok&&Player(server,0)->Get<Transform>()->Left()>200;
        auto &p=*Player(server,0); p.Get<InputState>()->buttons=0;
        EarnCheckpoint(server,p,1); MoveTo(p,1700,1000); ResolveCourse(server); publish(40);
        for(auto &client:clients) {
            auto *copy=Player(*client,0);
            ok=ok&&copy->Get<Respawn>()->deaths==1&&Near(copy->Get<Transform>()->Left(),2070);
            for(int i=1;i<4;++i) ok=ok&&Player(*client,i)->Get<Respawn>()->deaths==0;
        }
        UnderLedge(server,p); ResolveCourse(server);
        Step(server,0.06f,clock); publish(41);
        for(auto &client:clients) {
            auto *copy=Player(*client,0);
            ok=ok&&copy->Get<Knockback>()->remaining>0&&copy->Get<RigidBody>()->velocity.y>0&&
                Near(copy->Get<Transform>()->Left(),p.Get<Transform>()->Left())&&copy->Get<Respawn>()->deaths==1;
            for(int i=1;i<4;++i) ok=ok&&Player(*client,i)->Get<Knockback>()->remaining==0;
        }
        server.DestroyIf([](const GameObject &o) { return OwnerOf(o)==3; }); server.Flush(); publish(42);
        for(auto &client:clients) ok=ok&&Player(*client,3)==nullptr;
        char label[160]; std::snprintf(label,sizeof label,"four endpoint worlds (%s %s): input, respawn, knockback and removal converge",EncodingName(encoding),delta?"delta":"full");
        Check(ok,label);
    }
    std::printf("Milestone 4: input through the event system\n");
    {
        World iw; BuildCourse(iw);
        auto &runner=AddPlayer(iw,0); auto &race=*runner.Get<Racer>(); race.countdown=0;
        EventManager manager; // no clock: every event is due at once
        LocalInput controls(manager);
        int inputs=0;
        manager.Register(events::INPUT,[&](const Event &) { ++inputs; });
        std::set<SDL_Scancode> held;
        auto isDown=[&](SDL_Scancode key) { return held.count(key)!=0; };
        auto frame=[&]() { const size_t raised=controls.Poll(runner.Id(),isDown); manager.Handle(); controls.Apply(runner); return raised; };

        held={SDL_SCANCODE_D};
        Check(controls.Poll(runner.Id(),isDown)==1&&controls.Buttons()==0&&inputs==0,"pressing D raises one input event, queued: nothing changes before Handle()");
        manager.Handle(); controls.Apply(runner);
        Check(inputs==1&&runner.Get<InputState>()->buttons==InputState::Right,"handling it holds Right on the runner");
        Check(frame()==0&&inputs==1,"holding D raises nothing more");
        runner.Get<InputState>()->buttons=0; // a server snapshot lands with its older copy
        frame();
        Check(runner.Get<InputState>()->buttons==InputState::Right,"a snapshot overwriting the runner's buttons cannot erase a held key");
        const float startX=runner.Get<Transform>()->Left(); double clock=0;
        for(int i=0;i<60;++i) { frame(); Step(iw,1.0f/120,clock); }
        Check(runner.Get<Transform>()->Left()>startX+100,"input events drive the runner: half a second holding D runs right");
        held={SDL_SCANCODE_D,SDL_SCANCODE_SPACE}; frame();
        Check(inputs==2&&runner.Get<InputState>()->buttons==(InputState::Right|InputState::Jump),"Space adds Jump to what is held");
        held.clear(); frame();
        Check(inputs==4&&runner.Get<InputState>()->buttons==0,"releasing both raises an event each and clears the buttons");
        race.elapsed=12; race.checkpoint=1;
        held={SDL_SCANCODE_R}; frame(); Step(iw,1.0f/120,clock);
        Check(race.elapsed==0&&race.checkpoint==0&&race.countdown>2.9f,"R is an input event too: it starts a new run");
    }
    std::printf("Milestone 4: an input chord (Down with a direction) dashes\n");
    {
        World cw; BuildCourse(cw);
        auto &runner=AddPlayer(cw,0); runner.Get<Racer>()->countdown=0;
        const auto &dash=*runner.Get<Dash>();
        Timeline wall; // real time: the chord window is 0.2 s of it
        EventManager manager(&wall);
        LocalInput controls(manager);
        int chords=0;
        manager.Register(events::CHORD,[&](const Event &e) { chords+=e.GetText("name")==DASH_CHORD; });
        std::set<SDL_Scancode> held;
        auto isDown=[&](SDL_Scancode key) { return held.count(key)!=0; };
        double clock=0;
        auto frame=[&]() { controls.Poll(runner.Id(),isDown); manager.Handle(); controls.Apply(runner); Step(cw,1.0f/120,clock); };
        for(int i=0;i<10;++i) frame(); // stand on the floor
        auto x=[&]() { return runner.Get<Transform>()->Left(); };

        held={SDL_SCANCODE_D}; frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(250)); // already running when Down joins in
        held={SDL_SCANCODE_D,SDL_SCANCODE_S}; frame(); frame();
        Check(chords==0&&dash.remaining==0,"Down pressed 0.25 s after a direction is no chord");
        held.clear(); frame();

        held={SDL_SCANCODE_S}; frame();
        held={SDL_SCANCODE_S,SDL_SCANCODE_D};
        controls.Poll(runner.Id(),isDown); manager.Handle(); controls.Apply(runner);
        Check(chords==0&&(controls.Buttons()&DASH)==0,"the chord is raised while D's input event is handled, so it waits for the next Handle()");
        Step(cw,1.0f/120,clock);
        const float before=x();
        frame();
        Check(chords==1&&(runner.Get<InputState>()->buttons&DASH)&&dash.remaining>0&&dash.direction==1,
              "the next Handle() delivers one chord event: DASH is held and a dash starts to the right");
        for(int i=0;i<24;++i) frame(); // the dash's 0.16 s, and a little running after it
        Check(x()-before>150,"a dash covers far more ground than running (about 83px in that time)");
        Check(chords==1&&dash.remaining==0&&dash.cooldown>0,"holding the chord dashes once");

        held={SDL_SCANCODE_S}; frame(); held={SDL_SCANCODE_S,SDL_SCANCODE_D}; frame(); frame();
        Check(chords==2&&dash.remaining==0,"pressing it again during the cooldown raises the chord but does not dash");
        held.clear(); for(int i=0;i<120;++i) frame();
        held={SDL_SCANCODE_DOWN}; frame(); held={SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT}; frame(); frame();
        Check(chords==3&&dash.remaining>0&&dash.direction==-1,"after the cooldown, Down+Left dashes left");

        held.clear(); for(int i=0;i<120;++i) frame();
        held={SDL_SCANCODE_SPACE}; frame(); frame(); // in the air
        held={SDL_SCANCODE_SPACE,SDL_SCANCODE_S}; frame(); held={SDL_SCANCODE_SPACE,SDL_SCANCODE_S,SDL_SCANCODE_D}; frame(); frame();
        Check(chords==4&&dash.remaining==0,"a dash needs the ground: in the air the chord does nothing");
    }
    std::printf("Milestone 4: replay - a kill cam and replay keys, driven by events\n");
    {
        World rw; BuildCourse(rw);
        auto &runner=AddPlayer(rw,0); auto &racer=*runner.Get<Racer>(); racer.countdown=0;
        Timeline game; // the game's clock: real time, as in the game
        EventManager manager(&game);
        RaceEvents race(manager,rw); // the spawn waits RESPAWN_SECONDS on `game`
        LocalInput controls(manager);
        RaceReplay replay(manager,game,true,[&]() { return runner.Id(); }); // practice: freezes the race
        std::set<SDL_Scancode> held;
        auto isDown=[&](SDL_Scancode key) { return held.count(key)!=0; };
        double clock=0;
        auto frame=[&]() { // practice's update, in the same order
            controls.Poll(runner.Id(),isDown); manager.Handle(); controls.Apply(runner);
            if(!replay.FreezesLive()) Step(rw,1.0f/120,clock,{},&race);
            replay.Update(rw);
        };
        auto press=[&](SDL_Scancode key) { held.insert(key); frame(); held.erase(key); frame(); };
        // Frames every 4 ms of real time, until `done` or `seconds` have passed.
        auto runFor=[&](double seconds,const std::function<bool()> &done) {
            const auto until=std::chrono::steady_clock::now()+std::chrono::duration<double>(seconds);
            while(std::chrono::steady_clock::now()<until) {
                frame();
                if(done&&done()) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            return false;
        };
        auto toSaw=[&]() { MoveTo(runner,Kind(rw,"saw")->Get<Transform>()->Center().x-22); };

        frame();
        Check(replay.Recorder().Recording()&&replay.View().recording,"recording starts with the race, by a replay_record_start event");
        runFor(0.3,{});
        Check(replay.Recorder().Data().frames.size()>20&&!replay.Playing(),"every frame of the live race is captured");

        toSaw();
        runFor(0.2,[&]() { return racer.down; });
        Check(racer.down&&!replay.Playing(),"a saw kills the runner; the kill cam waits KILLCAM_DELAY on the game's Timeline");
        const bool started=runFor(1.0,[&]() { return replay.Playing(); });
        Check(started&&replay.View().killCam&&game.IsPaused()&&replay.FreezesLive(),
              "then its replay_play is due: the kill cam plays, and practice pauses the game's Timeline");
        Check(replay.View().speed==static_cast<float>(KILLCAM_SPEED)&&replay.View().length<=KILLCAM_SECONDS+0.01f,
              "the kill cam plays the last 3 s at 0.5x, from the speed in its replay_play event");
        Check(Player(replay.PlaybackWorld(),0)!=nullptr,"playback shows the recorded race in a world of its own");
        bool sawDeath=false,stayedDown=true;
        runFor(KILLCAM_SECONDS/KILLCAM_SPEED+1.0,[&]() { // 3 s of race at 0.5x: 6 s
            sawDeath|=replay.View().event.rfind("DEATH: SAW",0)==0;
            stayedDown&=racer.down;
            return !replay.Playing();
        });
        Check(sawDeath,"the recorded death is raised again when playback reaches it, on the replay's own manager");
        Check(stayedDown&&!replay.Playing(),"the race stays frozen while it plays: the spawn waits on the paused Timeline");
        frame(); // replay_finished
        Check(!game.IsPaused()&&!replay.FreezesLive()&&racer.down,"replay_finished resumes the game's Timeline");
        Check(runFor(1.0,[&]() { return !racer.down; })&&racer.protection>0,"and the spawn arrives after the rest of its delay");
        runFor(0.4,{});

        press(SDL_SCANCODE_P);
        Check(replay.Playing()&&!replay.View().killCam&&game.IsPaused(),"P is an input event too: it raises replay_play for the whole tape");
        press(SDL_SCANCODE_O);
        Check(replay.View().paused,"O pauses playback (replay_pause)");
        press(SDL_SCANCODE_3);
        Check(replay.View().speed==2.0f,"3 sets 2x (replay_speed)");
        press(SDL_SCANCODE_O);
        Check(!replay.View().paused&&replay.Playing(),"O again resumes it");
        press(SDL_SCANCODE_P); frame();
        Check(!replay.Playing()&&!game.IsPaused(),"P stops it (replay_stop), and the race resumes");

        press(SDL_SCANCODE_P);
        press(SDL_SCANCODE_D);
        Check(replay.Playing(),"a run key pressed as a replay starts does not skip it");
        runFor(REPLAY_SKIP_GRACE+0.05,{});
        press(SDL_SCANCODE_D); frame();
        Check(!replay.Playing()&&!game.IsPaused(),"once it has played a moment, a run key skips it");

        press(SDL_SCANCODE_L);
        const size_t clip=replay.Recorder().Data().frames.size();
        Check(!replay.Recorder().Recording()&&replay.Recorder().Seconds()>0.5,"L raises replay_record_stop: recording ends and the clip is kept");
        runFor(0.1,{});
        Check(replay.Recorder().Data().frames.size()==clip,"nothing more is recorded");
        press(SDL_SCANCODE_P);
        Check(replay.Playing(),"P plays the kept clip");
        press(SDL_SCANCODE_P); frame();
        toSaw();
        runFor(0.2,[&]() { return racer.down; });
        runFor(0.6,{});
        Check(!replay.Playing(),"with recording off a death plays no kill cam: there is no fresh tape");
        press(SDL_SCANCODE_L);
        Check(replay.Recorder().Recording()&&replay.Recorder().Data().frames.size()<=2,"L again starts a fresh recording");
    }
    {
        World nw; BuildCourse(nw);
        auto &runner=AddPlayer(nw,0);
        Timeline game;
        EventManager manager(&game);
        RaceReplay replay(manager,game,false,[&]() { return runner.Id(); }); // a network race
        auto frame=[&]() { manager.Handle(); replay.Update(nw); std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
        for(int i=0;i<20;++i) frame();
        Event notice(RACE_NOTICE); // a death notice from the server, as a client receives it
        notice.Text("kind","death").Text("cause","saw").Object("object",runner.Id());
        notice.remote=true; notice.source=SOURCE_LOCAL;
        manager.Raise(notice);
        frame();
        bool started=false;
        for(int i=0;i<300&&!started;++i) { frame(); started=replay.Playing(); }
        Check(started&&replay.View().killCam,"a client's kill cam starts from the server's death notice");
        const size_t before=replay.Recorder().Data().frames.size();
        frame(); frame();
        Check(!game.IsPaused()&&!replay.FreezesLive()&&replay.Recorder().Data().frames.size()==before+2,
              "in a network race nothing pauses, and recording goes on during playback");
        bool namedDeath=false;
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(8); // 6 s at 0.5x
        while(replay.Playing()&&std::chrono::steady_clock::now()<until) { frame(); namedDeath|=replay.View().event=="DEATH: SAW"; }
        Check(namedDeath&&!replay.Playing(),"the replayed death notice is named like a death event: DEATH: SAW");
    }
    std::printf("Milestone 4: collisions, deaths and spawns through the event system\n");
    {
        World ew; BuildCourse(ew);
        auto &runner=AddPlayer(ew,0); runner.Get<Racer>()->countdown=0;
        EventManager manager; // no clock, so no respawn delay: a spawn is handled the step after its death
        RaceEvents race(manager,ew,{},0.0);
        std::vector<Event> seen;
        manager.Register(std::vector<EventType>{events::COLLISION,events::DEATH,events::SPAWN},[&](const Event &e) { seen.push_back(e); });
        auto first=[&](const char *type) { for(const Event &e:seen) if(e.Is(type)) return e; return Event(); };
        // A runner put on the floor also lands on it that step: find the meeting with `b`.
        auto with=[&](ObjectId b) { for(const Event &e:seen) if(e.Is(events::COLLISION)&&e.GetObject("b")==b) return e; return Event(); };
        auto meetings=[&](ObjectId b) { int n=0; for(const Event &e:seen) n+=e.Is(events::COLLISION)&&e.GetObject("b")==b; return n; };
        double clock=0;
        auto steps=[&](int n) { for(int i=0;i<n;++i) Step(ew,1.0f/120,clock,{},&race); };

        GameObject &saw=*Kind(ew,"saw");
        MoveTo(runner,saw.Get<Transform>()->Center().x-22);
        steps(1);
        const Event hit=with(saw.Id());
        Check(hit.Is(events::COLLISION)&&hit.GetObject("a")==runner.Id()&&runner.Get<Respawn>()->deaths==0,
              "touching a saw raises a collision event (runner, saw), handled in the step it happens");
        steps(1);
        const Event death=first(events::DEATH);
        Check(death.GetText("cause")=="saw"&&death.age==1&&runner.Get<Respawn>()->deaths==1&&runner.Get<Racer>()->down,
              "its handler raises a death - a chain, one older - handled the next step: counted, runner down");
        steps(1);
        const Event spawn=first(events::SPAWN);
        Check(spawn.Is(events::SPAWN)&&spawn.age==2&&Near(runner.Get<Transform>()->Left(),90)&&!runner.Get<Racer>()->down&&runner.Get<Racer>()->protection>0,
              "the death raises a spawn, which stands the runner on its spawn point, protected");
        steps(60);
        Check(runner.Get<Respawn>()->deaths==1&&meetings(saw.Id())==1,"one hit is one collision and one death, not one per frame");

        seen.clear();
        EarnCheckpoint(ew,runner,1);
        MoveTo(runner,1700,1000);
        steps(3);
        Check(first(events::DEATH).GetText("cause")=="death-zone"&&runner.Get<Respawn>()->deaths==2&&Near(runner.Get<Transform>()->Left(),2070),
              "falling into the pit raises a death (the engine's RespawnEvents), and the spawn uses the last checkpoint");

        seen.clear();
        GameObject &ledge=*Kind(ew,"platform"); const auto &lt=*ledge.Get<Transform>();
        MoveTo(runner,lt.Center().x-22,lt.Bottom()+1); runner.Get<RigidBody>()->velocity.y=-400;
        steps(1);
        const Event bump=with(ledge.Id());
        Check(bump.GetText("side")=="ceiling"&&runner.Get<Knockback>()->remaining>0&&
              runner.Get<RigidBody>()->velocity.y>0&&ledge.Get<Impact>()->amount>0.9f,
              "jumping into a ledge: physics reports it, and the collision event (side ceiling) knocks the runner back and pops the ledge");

        seen.clear();
        auto &other=AddPlayer(ew,1); other.Get<Racer>()->countdown=0;
        MoveTo(other,200); GiveBoost(other);
        MoveTo(runner,200,other.Get<Transform>()->Top()-57); runner.Get<RigidBody>()->velocity.y=60;
        steps(1);
        const Event stomp=with(other.Id());
        Check(stomp.GetObject("a")==runner.Id()&&stomp.GetText("side")=="floor"&&runner.Get<RigidBody>()->velocity.y<0&&
              other.Get<Boost>()->remaining==0&&other.Get<Boost>()->stomped>0,
              "landing on a runner's head is a collision event (side floor): the stomper bounces, the other loses its boost");
    }
    {
        World dw; BuildCourse(dw);
        auto &p=AddPlayer(dw,0); auto &race=*p.Get<Racer>(); race.countdown=0;
        Timeline clock; // real time: the respawn delay waits on it
        EventManager manager(&clock);
        RaceEvents raceEvents(manager,dw,{},0.1);
        MoveTo(p,Kind(dw,"saw")->Get<Transform>()->Center().x-22);
        double seconds=0;
        for(int i=0;i<3;++i) Step(dw,1.0f/120,seconds,{},&raceEvents);
        const Vec2 at=p.Get<Transform>()->position;
        p.Get<InputState>()->buttons=InputState::Right|InputState::Jump|RESTART;
        for(int i=0;i<5;++i) Step(dw,1.0f/120,seconds,{},&raceEvents);
        Check(race.down&&p.Get<Respawn>()->deaths==1&&p.Get<Transform>()->position.x==at.x&&p.Get<Transform>()->position.y==at.y,
              "while its spawn waits on the Timeline the runner is down: it holds still, ignores its keys, and R cannot restart it");
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        p.Get<InputState>()->buttons=0;
        Step(dw,1.0f/120,seconds,{},&raceEvents);
        Check(!race.down&&Near(p.Get<Transform>()->Left(),90)&&race.protection>0&&p.Get<Respawn>()->deaths==1,
              "when its time comes the spawn event stands it on its spawn point");
    }
    {
        World ow; BuildCourse(ow);
        auto &mine=AddPlayer(ow,0),&theirs=AddPlayer(ow,1);
        mine.Get<Racer>()->countdown=theirs.Get<Racer>()->countdown=0;
        EventManager manager;
        RaceEvents raceEvents(manager,ow,OwnedBy(0),0.0);
        MoveTo(theirs,Kind(ow,"saw")->Get<Transform>()->Center().x-22);
        double seconds=0;
        for(int i=0;i<3;++i) Step(ow,1.0f/120,seconds,OwnedBy(0),&raceEvents);
        Check(theirs.Get<Respawn>()->deaths==0&&!theirs.Get<Racer>()->down,"an ownership-filtered simulation ignores runners outside its authority");
        manager.Raise(Event(events::DEATH).Object("object",theirs.Id()));
        manager.Handle(); manager.Handle();
        Check(theirs.Get<Respawn>()->deaths==0&&!theirs.Get<Racer>()->down,"and a death event about it (one from the network, say) does not move it here");
    }
    std::printf("Fallen cogs: a death drops a cog, a delayed event rusts it, a grab cancels the rust\n");
    {
        World cw; BuildCourse(cw);
        auto &runner=AddPlayer(cw,0); runner.Get<Racer>()->countdown=0;
        Timeline clock; // real time: the spawn and the rust wait on it
        EventManager manager(&clock);
        RaceEvents race(manager,cw,{},0.05);
        FallenCogs cogs(manager,cw,{},0.2); // rusts 0.2 s after it drops
        std::vector<Event> news;
        manager.Register(std::vector<EventType>{COG_DROP,COG_TAKEN,COG_RUST},[&](const Event &e) { news.push_back(e); });
        auto count=[&](const char *type) { int n=0; for(const Event &e:news) n+=e.Is(type); return n; };
        auto onCourse=[&]() { int n=0; cw.Each<Cog>([&](GameObject &,Cog &) { ++n; }); return n; };
        double clockSeconds=0;
        auto steps=[&](int n) { for(int i=0;i<n;++i) { Step(cw,1.0f/120,clockSeconds,{},&race); cogs.Update(); } };
        auto wait=[&](double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); steps(2); };
        // Stands a runner on the floor at x by its real height: a boosted runner is taller.
        auto standAt=[&](GameObject &p,float x) { MoveTo(p,x,FLOOR_Y-p.Get<Transform>()->size.y); };
        auto die=[&](GameObject &p) { // into the first saw, unprotected
            p.Get<Racer>()->protection=0; standAt(p,Kind(cw,"saw")->Get<Transform>()->Center().x-22); steps(3);
        };

        die(runner);
        const float fellAt=runner.Get<Transform>()->Center().x;
        GameObject *cog=Kind(cw,"cog");
        Check(runner.Get<Racer>()->down&&onCourse()==1&&count(COG_DROP)==1&&cog&&cog->Get<Cog>()->from==0&&
              std::fabs(cog->Get<Transform>()->Center().x-fellAt)<1,
              "a death event drops one cog where the runner fell, marked with its owner, and raises cog_drop");
        Check(count(COG_RUST)==0,"the cog's cog_rust waits on the Timeline");
        wait(0.25);
        Check(onCourse()==0&&count(COG_RUST)==1&&!runner.Get<Racer>()->down,"untouched, the cog rusts away when its delayed cog_rust comes due");

        die(runner);
        wait(0.08); // back on its spawn point, protected from the saw for a moment
        standAt(runner,Kind(cw,"cog")->Get<Transform>()->Center().x-22);
        steps(2);
        Check(onCourse()==0&&count(COG_TAKEN)==1&&runner.Get<Boost>()->remaining>COG_BOOST_SECONDS-0.1f,
              "a runner touching a cog takes it: the cog goes, the runner gets the cog's 20 s boost, and cog_taken is raised");
        const Event taken=[&]() { for(const Event &e:news) if(e.Is(COG_TAKEN)) return e; return Event(); }();
        Check(taken.GetInt("from")==0&&taken.GetInt("by")==0&&CogNews(taken,0)=="YOU TOOK BACK YOUR OWN COG",
              "cog_taken names who dropped the cog and who took it");
        wait(0.25);
        Check(count(COG_RUST)==1,"taking a cog cancels its pending cog_rust, so it never fires");

        auto &other=AddPlayer(cw,1); other.Get<Racer>()->countdown=0;
        die(runner);
        wait(0.08);
        GiveBoost(runner); // a potion's boost, shorter than a cog's
        const float spot=Kind(cw,"cog")->Get<Transform>()->Center().x;
        standAt(runner,spot-22); standAt(other,spot-22); other.Get<Racer>()->protection=1;
        steps(2);
        Check(count(COG_TAKEN)==2&&onCourse()==0&&other.Get<Boost>()->remaining==0&&runner.Get<Boost>()->remaining>COG_BOOST_SECONDS-0.1f,
              "two runners on one cog: one takes it, and the cog tops a potion's boost up to 20 s");
        Event grabbed(COG_TAKEN); grabbed.Int("from",0).Int("by",1);
        Check(CogNews(grabbed,1)=="YOU GRABBED P1'S COG"&&CogNews(grabbed,0)=="P2 GRABBED YOUR COG"&&CogNews(grabbed,2)=="P2 GRABBED P1'S COG",
              "the banner reads from each player's side");
    }
    {
        World nw; BuildCourse(nw);
        auto &runner=AddPlayer(nw,0);
        Timeline game;
        EventManager manager(&game);
        RaceReplay replay(manager,game,false,[&]() { return runner.Id(); });
        auto frame=[&]() { manager.Handle(); replay.Update(nw); std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
        for(int i=0;i<20;++i) frame();
        Event notice(RACE_NOTICE); // the server's notice of a grabbed cog, as a client receives it
        notice.Text("kind",COG_TAKEN).Int("from",1).Int("by",0);
        notice.remote=true; notice.source=SOURCE_LOCAL;
        manager.Raise(notice);
        for(int i=0;i<20;++i) frame();
        manager.Raise(Event(events::REPLAY_PLAY));
        bool named=false;
        for(int i=0;i<2000&&(i<5||replay.Playing());++i) { frame(); named|=replay.View().event=="COG TAKEN"; }
        Check(named,"a replay names a recorded cog notice as it plays: COG TAKEN");
    }
    std::printf("%s\n",failures?"FAILED":"ALL GAMEPLAY CHECKS PASSED");
    return failures?1:0;
}
