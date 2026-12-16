// Real GLES3 calls plus the common App API. Including GLES first intentionally
// checks that app.hpp no longer depends on desktop GL constants in a web build.
#include <GLES3/gl3.h>
#include <fuhgl/app.hpp>
#include <fuhgl/web_input.hpp>
#include <fuhgl/web_host.hpp>
#include <emscripten.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace {
fuhgl::web::Input input;
fuhgl::web::HostServices host;
std::unique_ptr<fuhgl::App> app; // owner persists after main returns
GLuint resource = 0;
int starts=0, updates=0, renders=0, shutdowns=0, stopMode=0;
double simulation=0;
bool failInit=false, renderError=false;

void status(const char* result,const char* message) {
    EM_ASM({
        document.documentElement.dataset.result=UTF8ToString($0);
        document.getElementById('status').textContent=UTF8ToString($1);
    },result,message);
}

void publish(float delta) {
    EM_ASM({
        const d=document.documentElement.dataset;
        d.starts=$0;d.updates=$1;d.renders=$2;d.shutdowns=$3;d.delta=$4;
        d.input=$5;d.host=$6;d.resource=$7;
        document.getElementById('frames').textContent=$1+' updates · '+$2+' renders';
        document.getElementById('delta').textContent=($4*1000).toFixed(2)+' ms';
        document.getElementById('services').textContent=($5&&$6?'Input + host attached':'Services detached');
        document.getElementById('runs').textContent=$0+' starts · '+$3+' shutdowns';
    },starts,updates,renders,shutdowns,delta,static_cast<int>(input.isActive()),
       static_cast<int>(host.isActive()),static_cast<int>(resource!=0));
}
void rect(int x,int y,int width,int height,float r,float g,float b) {
    glScissor(x,y,width,height);
    glClearColor(r,g,b,1);glClear(GL_COLOR_BUFFER_BIT);
}
bool pixelIs(int x,int y,int r,int g,int b) {
    GLubyte pixel[4]{};
    glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
    return std::abs(int(pixel[0])-r)<=4&&std::abs(int(pixel[1])-g)<=4&&
           std::abs(int(pixel[2])-b)<=4&&pixel[3]==255;
}
void makeApp() {
    app=std::make_unique<fuhgl::App>();
    app->setTitle("FuhGLCore – Browser App").setSize(640,360)
       .onInit([](fuhgl::Window& window) {
           ++starts;
           // Optional adapters are explicit, not mandatory dependencies of App.
           if (!input.start() || !host.start()) return false;
           glGenBuffers(1,&resource);
           glBindBuffer(GL_ARRAY_BUFFER,resource);
           const float vertices[]{0.f,1.f};
           glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
           glBindBuffer(GL_ARRAY_BUFFER,0);
           const bool correct=window.isOpen()&&glIsBuffer(resource)&&glGetError()==GL_NO_ERROR&&
               app->platformProfile().kind==fuhgl::PlatformKind::Web;
           simulation=0;renderError=false;
           publish(0);
           return correct&&!failInit;
       })
       .onUpdate([](float dt) {
           ++updates;simulation+=dt;
           input.poll();host.pollText();host.pollResult();
           if(stopMode==1) app->requestStop();
       })
       .onRender([](fuhgl::Window& window,float dt) {
           ++renders;
           const int width=window.framebufferWidth(),height=window.framebufferHeight();
           if(width>8&&height>8) {
               glViewport(0,0,width,height);
               glDisable(GL_SCISSOR_TEST);
               glClearColor(.055f,.095f,.14f,1);glClear(GL_COLOR_BUFFER_BIT);
               glEnable(GL_SCISSOR_TEST);
               const int corner=std::max(2,height/15);
               rect(0,0,corner,corner,.12f,.75f,.56f);
               rect(width-corner,height-corner,corner,corner,.12f,.75f,.56f);
               const int tile=std::max(4,height/6);
               const int x=std::clamp(int(width*(.5+.30*std::sin(simulation)))-tile/2,0,width-tile);
               rect(x,height/2-tile/2,tile,tile,.26f,.58f,.96f);
               glDisable(GL_SCISSOR_TEST);
               if(!pixelIs(1,1,31,191,143)||!pixelIs(width-2,height-2,31,191,143)||glGetError()!=GL_NO_ERROR) {
                   renderError=true;app->requestStop();
               }
           }
           publish(dt);
           if(stopMode==2) app->requestStop();
       })
       .onShutdown([](fuhgl::Window& window,fuhgl::AppStopReason reason) {
           ++shutdowns;
           input.stop();host.stop();
           const bool hadContext=window.isOpen();
           bool cleaned=true;
           if(hadContext&&resource) {
               glDeleteBuffers(1,&resource);
               cleaned=!glIsBuffer(resource)&&glGetError()==GL_NO_ERROR;
           }
           resource=0;
           EM_ASM({
               const d=document.documentElement.dataset;
               d.reason=$0;d.contextAtShutdown=$1;d.cleaned=$2;
           },static_cast<int>(reason),static_cast<int>(hadContext),static_cast<int>(cleaned));
           publish(0);
           if(renderError||!cleaned)status("failed","GL lifecycle check failed");
           else if(reason==fuhgl::AppStopReason::ContextLost)status("context-lost","WebGL context lost — reload to restart.");
           else if(reason==fuhgl::AppStopReason::InitializationFailed)status("init-failed","Initialization failed; resources released.");
           else if(reason==fuhgl::AppStopReason::SchedulerFailed)status("schedule-failed","Browser scheduling failed.");
           else status("stopped","App stopped; resources and listeners released.");
       });
}

int start(int fps,float fixedDelta,bool rejectInit) {
    if(!app)makeApp();
    if(app->running())return 1;
    failInit=rejectInit;stopMode=0;
    app->setMaxFps(fps).setFixedDeltaTime(fixedDelta);
    const int result=app->run();
    if(result==0&&app->running())status("running","WebGL 2 App running — browser owns scheduling");
    else if(result!=0&&starts==0)status("unsupported","WebGL 2 or browser canvas unavailable.");
    return result;
}
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_app_start(int fps,float fixedDelta,int rejectInit){return start(fps,fixedDelta,rejectInit!=0);}
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_app_stop(){if(app)app->requestStop();}
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_app_stop_in(int mode){stopMode=mode;}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_app_active(){return app&&app->running();}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_app_open(){return app&&app->window().isOpen();}
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_app_destroy(){
    input.stop();host.stop();
    // App destructor cancels an outstanding request without invoking callbacks.
    // The test disposes the GL context; no further user frame can execute.
    app.reset();resource=0;publish(0);status("destroyed","App owner destroyed; no pending frames.");
}
}
int main() {
    const int result=start(0,0,false);
    EM_ASM({ document.documentElement.dataset.mainReturned='1'; });
    return result;
}
