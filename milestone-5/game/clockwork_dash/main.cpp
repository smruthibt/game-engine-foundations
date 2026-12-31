#include "Bench.hpp"
#include "FallenCogs.hpp"
#include "Game.hpp"
#include "GameEvents.hpp"
#include "RaceReplay.hpp"
#include "engine/Engine.hpp"
#include "engine/Input.hpp"

#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <string>
#include <vector>

using namespace engine;
namespace {
const char *Value(int argc,char **argv,const char *flag,const char *fallback) {
    for(int i=1;i+1<argc;++i) if(std::strcmp(argv[i],flag)==0) return argv[i+1];
    return fallback;
}
bool Flag(int argc,char **argv,const char *flag) {
    for(int i=1;i<argc;++i) if(std::strcmp(argv[i],flag)==0) return true;
    return false;
}
int Number(int argc,char **argv,const char *flag,int fallback) {
    const auto s=Value(argc,argv,flag,nullptr); return s?std::atoi(s):fallback;
}
double Decimal(int argc,char **argv,const char *flag,double fallback) {
    const auto s=Value(argc,argv,flag,nullptr); return s?std::atof(s):fallback;
}
// --keys "D@3-6,Space@4.2-4.4": each key held from one time to another, in seconds since
// the window opened. A scripted key reaches the game exactly as a pressed one does: the
// engine's InputEvents raises its input events, so chords, the replay keys and the
// runner all see it. For demos and screenshots that need a run played the same way.
struct ScriptedKey { SDL_Scancode key; double from,to; };
bool ParseKeys(const std::string &text,std::vector<ScriptedKey> &out) {
    size_t i=0;
    while(i<text.size()) {
        size_t comma=text.find(',',i); if(comma==std::string::npos) comma=text.size();
        const std::string item=text.substr(i,comma-i);
        const size_t at=item.find('@'),dash=at==std::string::npos?at:item.find('-',at+1);
        if(dash==std::string::npos) return false;
        const SDL_Scancode key=SDL_GetScancodeFromName(item.substr(0,at).c_str());
        if(key==SDL_SCANCODE_UNKNOWN) return false;
        out.push_back({key,std::atof(item.substr(at+1,dash-at-1).c_str()),std::atof(item.substr(dash+1).c_str())});
        i=comma+1;
    }
    return true;
}
void Usage() {
    std::puts("Clockwork Dash\n"
              "  clockwork_dash [practice]       play a solo practice run\n"
              "  clockwork_dash server           host the shared race (headless)\n"
              "  clockwork_dash client           join a race (use --host for another computer)\n"
              "  clockwork_dash bench-server     timed, uncapped race server (Part 1C benchmark)\n"
              "  clockwork_dash bench-client     scripted runner with no window, for bench-server\n"
              "  --clients C --moving M --static S --iterations N --warmup W   benchmark settings\n"
              "  --host HOST                     server hostname or IPv4 address (client mode)\n"
              "  --port-base N                   default 8650\n"
              "  --encoding text|binary          default binary\n"
              "  --delta on|off                  default off\n"
              "  --width W --height H --x X --y Y window layout\n"
              "  --seconds N --screenshot PATH   bounded run / PNG capture\n"
              "  --shot-at T                     take that screenshot T seconds in (default: 0.1 s before --seconds)\n"
              "  --event-log                     print every event raised and handled\n"
              "  --replay-after N                play the recording back N seconds in (for screenshots)\n"
              "  --keys \"D@3-6,Space@4.2-4.4\"    hold keys between two times in seconds (scripted demo)\n"
              "Controls: A/D or arrows to run, Space/W/Up to jump, S+A/D or Down+arrow together to dash,\n"
              "          R for a new run, Esc to exit.\n"
              "Replay:   dying plays a 0.5x kill cam; P plays the last 8 s or stops, O pauses, 1/2/3 set\n"
              "          0.5x/1x/2x, a run or jump key skips, L stops or restarts recording.\n"
              "Cogs:     every death drops a cog; the first runner to touch it gets a 20 s boost,\n"
              "          and an untouched cog rusts away after 10 s (practice and client-server).\n"
              "Multiplayer uses a ZeroMQ server; clients connect with --host.");
}
// --event-log prints every raise and handle: an asynchronous chain has no stack trace to read.
void LogEvents(EventManager &manager,bool on) {
    // Failures are always visible, even when verbose event logging is disabled.
    manager.SetErrorHandler([](const Event &event,std::exception_ptr error) {
        try { if(error) std::rethrow_exception(error); }
        catch(const std::exception &e) { std::fprintf(stderr,"[event error] %s: %s\n",event.Describe().c_str(),e.what()); }
        catch(...) { std::fprintf(stderr,"[event error] %s: unknown exception\n",event.Describe().c_str()); }
    });
    if(on) manager.SetLog([](const std::string &line) { std::printf("[events] %s\n",line.c_str()); });
}

int ServerMain(int port,const NetOptions &options,int seconds,bool eventLog) {
    Engine app;
    if(!app.InitHeadless()) return 1;
    SceneServer scene(app,clockwork::ServerConfig(port),options);
    clockwork::BuildCourse(scene.GetWorld());
    // Milestone 4: the server simulates, so the race's collisions, deaths and spawns are its events.
    EventManager eventManager(&app.GetGameTime());
    LogEvents(eventManager,eventLog);
    clockwork::RaceEvents race(eventManager,scene.GetWorld());
    clockwork::FallenCogs cogs(eventManager,scene.GetWorld()); // after race: deaths drop cogs
    clockwork::ServerRaceNetwork networkEvents(scene,eventManager);
    double elapsed=0;
    SceneServer::Callbacks callbacks;
    callbacks.onJoin=[](World &world,int id) { clockwork::AddPlayer(world,id); };
    callbacks.step=[&](World &world,float dt) {
        clockwork::Step(world,dt,elapsed,{},&race);
        cogs.Update();
        if(seconds>0&&elapsed>=seconds) scene.Stop();
    };
    std::printf("Clockwork Dash server / port %d / %s\n",port,options.Describe().c_str());
    const bool ok=scene.Run(callbacks);
    app.Shutdown();
    return ok?0:1;
}

int Play(int argc,char **argv,int port,const NetOptions &options,bool practice) {
    Engine app;
    // Milestone 4: one event manager per window, its events stamped by the game's Timeline.
    EventManager eventManager(&app.GetGameTime());
    LogEvents(eventManager,Flag(argc,argv,"--event-log"));
    auto clientConfig=clockwork::ClientConfig(port);
    clientConfig.host=Value(argc,argv,"--host","localhost");
    SceneClient net(clientConfig,options);
    if(!practice&&!net.Join()) {
        std::fprintf(stderr,"Could not join Clockwork Dash: %s\nStart ./build/clockwork_dash server first.\n",net.LastError().c_str());
        return 1;
    }
    const int owner=practice?0:net.Id();
    const std::string title="Clockwork Dash | "+(practice?std::string("Practice"):std::string("CS Player ")+std::to_string(owner+1));
    if(!app.Init(title.c_str(),Number(argc,argv,"--width",1280),Number(argc,argv,"--height",720))) return 1;
    if(Flag(argc,argv,"--x")) SDL_SetWindowPosition(app.GetWindow(),Number(argc,argv,"--x",0),Number(argc,argv,"--y",0));
    SDL_SetRenderLogicalPresentation(app.GetRenderer(),1600,900,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    app.SetTargetFrameRate(120);
    World solo;
    World &world=practice?solo:net.GetWorld();
    if(practice) { clockwork::BuildCourse(world); clockwork::AddPlayer(world,owner); }
    // Practice simulates here; CS clients handle server notifications and render snapshots.
    std::unique_ptr<clockwork::RaceEvents> race;
    std::unique_ptr<clockwork::FallenCogs> cogs;
    if(practice) {
        race=std::make_unique<clockwork::RaceEvents>(eventManager,world);
        cogs=std::make_unique<clockwork::FallenCogs>(eventManager,world);
    }
    auto &mutex=app.GetWorldMutex();
    auto &cameraObject=world.Create("camera");
    const ObjectId cameraId=cameraObject.Id();
    auto &camera=cameraObject.Add<Camera>();
    camera.view={1600,900}; camera.boundsMin={0,0}; camera.boundsMax={clockwork::LEVEL_WIDTH,clockwork::LEVEL_HEIGHT};
    systems::AddScrollBoundaries(world,cameraId,560);
    clockwork::LocalInput controls(eventManager);
    // Milestone 4, Part 1.3: recording, the kill cam and the replay keys, all through events.
    // Practice freezes the race while a replay plays; a network race goes on.
    clockwork::RaceReplay replay(eventManager,app.GetGameTime(),practice,[&]() {
        const auto *me=clockwork::Player(world,owner); return me?me->Id():NO_OBJECT;
    });
    double seconds=0;
    float respawnFlash=0;
    int lastDeaths=0;
    // A grabbed cog: practice raises "cog_taken" itself; a client hears of it from the server.
    std::string cogNews;
    float cogNewsLeft=0;
    eventManager.Register(std::vector<EventType>{clockwork::COG_TAKEN,clockwork::RACE_NOTICE},[&](const Event &e) {
        const bool taken=e.Is(clockwork::COG_TAKEN)?!e.remote
                                                   :e.remote&&e.source==SOURCE_LOCAL&&e.GetText("kind")==clockwork::COG_TAKEN;
        if(taken) { cogNews=clockwork::CogNews(e,owner); cogNewsLeft=2.5f; }
    });
    if(!practice) {
        net.ShareEvents(eventManager,clockwork::ClientRequestEvents());
        eventManager.Register(events::INPUT,[&](const Event &e) {
            if(!e.remote&&e.GetBool("down")&&e.GetInt("key")==SDL_SCANCODE_R)
                eventManager.Raise(Event(clockwork::RESTART_REQUEST).Object("object",e.GetObject("object")));
        });
        eventManager.Register(clockwork::RACE_NOTICE,[&](const Event &e) {
            if(!e.remote||e.source!=SOURCE_LOCAL) return; // server-issued result only
            const auto *me=clockwork::Player(world,owner);
            if(me&&e.GetObject("object")==me->Id()&&e.GetText("kind")=="death") respawnFlash=1;
        });
    }
    bool shotTaken=false,shotFailed=false;
    const char *screenshot=Value(argc,argv,"--screenshot",nullptr);
    const double stopAfter=Decimal(argc,argv,"--seconds",0);
    const double shotAt=Decimal(argc,argv,"--shot-at",stopAfter>0?std::max(0.1,stopAfter-0.1):3.5);
    const double replayAfter=Decimal(argc,argv,"--replay-after",0);
    bool replayAsked=false;
    std::vector<ScriptedKey> script;
    if(const char *keys=Value(argc,argv,"--keys",nullptr); keys&&!ParseKeys(keys,script)) {
        std::fprintf(stderr,"Could not read --keys \"%s\": use KEY@FROM-TO, separated by commas.\n",keys); return 2;
    }
    const auto start=std::chrono::steady_clock::now();
    auto wallSeconds=[&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count(); };
    std::function<bool(SDL_Scancode)> keyboard; // empty: the real keyboard alone
    if(!script.empty()) keyboard=[&](SDL_Scancode key) {
        const double now=wallSeconds();
        for(const auto &s : script) if(s.key==key&&now>=s.from&&now<s.to) return true;
        return Input::IsKeyPressed(key);
    };
    app.Run([&](float dt) {
        if(Input::IsKeyJustPressed(SDL_SCANCODE_ESCAPE)) app.Stop();
        if(!practice&&!net.EventStreamHealthy()) {
            std::fprintf(stderr,"Event stream stopped: %s\n",net.LastEventError().c_str());
            app.Stop();
        }
        std::lock_guard<std::mutex> lock(mutex);
        // Keys that changed become "input" events; handling them updates the runner's
        // intent, which goes on the runner after Handle() (see LocalInput).
        const auto *runner=clockwork::Player(world,owner);
        controls.Poll(runner?runner->Id():NO_OBJECT,keyboard);
        eventManager.Handle();
        if(auto *me=clockwork::Player(world,owner)) {
            controls.Apply(*me);
            if(!practice) {
                me->Get<InputState>()->buttons &= ~clockwork::RESTART; // R travels only as an event
                net.StampLocal();
            }
        }
        if(practice) {
            if(!replay.FreezesLive()) { clockwork::Step(world,dt,seconds,{},race.get()); cogs->Update(); }
        }
        else seconds+=dt;
        if(auto *me=clockwork::Player(world,owner)) {
            const int deaths=me->Get<Respawn>()->deaths;
            if(practice&&deaths>lastDeaths) respawnFlash=1;
            lastDeaths=deaths;
            auto &cam=*world.Find(cameraId)->Get<Camera>();
            cam.target=me->Id(); systems::UpdateCameras(world);
        }
        if(replayAfter>0&&!replayAsked&&wallSeconds()>=replayAfter) { eventManager.Raise(Event(events::REPLAY_PLAY)); replayAsked=true; }
        replay.Update(world); // records this frame, and moves any playback on
        if(practice) world.Flush(); // deletes taken and rusted cogs (the network flushes its own worlds)
        respawnFlash=std::max(0.0f,respawnFlash-dt);
        cogNewsLeft=std::max(0.0f,cogNewsLeft-dt);
        if(stopAfter>0&&wallSeconds()>=stopAfter) app.Stop();
    },[&]() {
        std::lock_guard<std::mutex> lock(mutex);
        const auto &cam=*world.Find(cameraId)->Get<Camera>();
        const bool connected=practice||net.GetClient().Connected();
        if(replay.Playing()) {
            World &shown=replay.PlaybackWorld(); // the recorded race, in a world of its own
            clockwork::Draw(shown,app.GetRenderer(),clockwork::ReplayCamera(shown,owner,cam),owner,connected,practice,seconds,0);
        } else {
            clockwork::Draw(world,app.GetRenderer(),cam,owner,connected,practice,seconds,respawnFlash);
        }
        clockwork::DrawReplay(app.GetRenderer(),replay.View());
        if(!replay.Playing()) clockwork::DrawCogNews(app.GetRenderer(),cogNews,cogNewsLeft);
        if(screenshot&&!shotTaken&&wallSeconds()>=shotAt) {
            SDL_Surface *surface=SDL_RenderReadPixels(app.GetRenderer(),nullptr);
            shotFailed=!surface||!IMG_SavePNG(surface,screenshot);
            if(surface) SDL_DestroySurface(surface);
            if(shotFailed) std::fprintf(stderr,"Screenshot failed: %s\n",SDL_GetError());
            else std::printf("Saved %s\n",screenshot);
            shotTaken=true;
        }
    },practice?std::function<void(float)>{}:std::function<void(float)>{[&](float dt) { net.Tick(dt,mutex); }});
    if(!practice) net.Leave();
    app.Shutdown();
    return shotFailed?1:0;
}
}

int main(int argc,char **argv) {
    setvbuf(stdout,nullptr,_IOLBF,0);
    if(Flag(argc,argv,"--help")) { Usage(); return 0; }
    const std::string mode=argc>1?argv[1]:"practice";
    const bool bench=mode=="bench-server"||mode=="bench-client";
    if(mode!="practice"&&mode!="server"&&mode!="client"&&!bench) { Usage(); return 2; }
    clockwork::RegisterComponents();
    NetOptions options=clockwork::NetworkOptions();
    std::string error;
    if(!NetOptions::Parse(argc,argv,options,&error)) { std::fprintf(stderr,"%s\n",error.c_str()); return 2; }
    if(options.topology!=Topology::ClientServer||options.upstream!=Upstream::Input) {
        std::fprintf(stderr,"Clockwork Dash requires --topology cs and --upstream input.\n"); return 2;
    }
    const int port=Number(argc,argv,"--port-base",clockwork::DEFAULT_PORT);
    if(port<1024||port>64000) { std::fprintf(stderr,"Choose a port base between 1024 and 64000.\n"); return 2; }
    if(bench) {
        clockwork::BenchSettings settings; settings.port=port;
        settings.clients=Number(argc,argv,"--clients",settings.clients);
        settings.moving=Number(argc,argv,"--moving",settings.moving);
        settings.statics=Number(argc,argv,"--static",settings.statics);
        settings.iterations=Number(argc,argv,"--iterations",static_cast<int>(settings.iterations));
        settings.warmup=Number(argc,argv,"--warmup",static_cast<int>(settings.warmup));
        return mode=="bench-server"?clockwork::BenchServer(settings,options):clockwork::BenchClient(settings,options);
    }
    return mode=="server"?ServerMain(port,options,Number(argc,argv,"--seconds",0),Flag(argc,argv,"--event-log")):Play(argc,argv,port,options,mode=="practice");
}
