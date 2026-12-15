#include <fuhgl/window.hpp>
#include <fuhgl/web_frame_loop.hpp>
#include <fuhgl/web_host.hpp>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <algorithm>
#include <cstdint>
#include <string>

namespace {
fuhgl::Window window;
fuhgl::web::HostServices host;
fuhgl::web::FrameLoop loop; // destroyed before host and window
std::vector<std::uint8_t> imported;
int frames=0, results=0;
bool hasImported=false, contextLost=false;

// A small fingerprint makes the browser test verify actual C++ bytes, not
// merely echo DOM text; this is not a cryptographic checksum.
template<class Sequence>
std::uint32_t fingerprint(const Sequence& sequence){
    std::uint32_t hash=2166136261u;
    for(auto byte:sequence){hash^=static_cast<std::uint8_t>(byte);hash*=16777619u;}
    return hash;
}
void status(const char* result,const char* message){
    EM_ASM({
        document.documentElement.dataset.result=UTF8ToString($0);
        document.getElementById('status').textContent=UTF8ToString($1);
    },result,message);
}
void publish(const fuhgl::web::HostResult& result){
    ++results;
    EM_ASM({
        const d=document.documentElement.dataset;
        const operations=(['Clipboard read','Clipboard write','File import','Download request']);
        const statuses=(['Success','Cancelled','Unavailable','Denied','Too large','Invalid input','Failed']);
        d.results=$0;d.operation=$1;d.operationStatus=$2;d.resultSize=$3;d.resultHash=$4>>>0;d.filename=UTF8ToString($5);
        document.getElementById('operation').textContent=operations[$1]+': '+statuses[$2]+
          ($3?' · '+$3+' bytes':'')+(d.filename?' · '+d.filename:'');
    },results,static_cast<int>(result.operation),static_cast<int>(result.status),
       static_cast<int>(result.bytes.size()),fingerprint(result.bytes),result.filename.c_str());
}
bool frame(double){
    window.pollEvents();
    if(window.shouldClose()){
        host.stop();
        window.destroy();
        status(contextLost?"context-lost":"stopped",contextLost?"Context lost. Reload to restart.":"Host services stopped.");
        return false;
    }
    if(auto result=host.pollResult()){
        if(result->status==fuhgl::web::HostStatus::Success){
            if(result->operation==fuhgl::web::HostOperation::ClipboardRead){
                const std::string text(result->bytes.begin(),result->bytes.end());
                host.setText(text); // leaves an ongoing IME composition untouched
            }
            if(result->operation==fuhgl::web::HostOperation::ImportFile){
                imported=result->bytes;hasImported=true;
            }
        }
        publish(*result);
    }
    const auto& text=host.pollText();
    const int width=window.framebufferWidth(),height=window.framebufferHeight();
    if(width>0&&height>0){
        glViewport(0,0,width,height);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(.055f,.095f,.14f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        // Three simple WebGL bars represent C++ UTF-8 size, imported bytes
        // and composition/operation state, independent of the host DOM.
        const auto bar=[&](int y,double ratio,float r,float g,float b){
            const int length=std::max(1,static_cast<int>(width*std::clamp(ratio,.0,1.0)));
            glScissor(0,y,length,std::max(1,height/5));
            glClearColor(r,g,b,1);glClear(GL_COLOR_BUFFER_BIT);
        };
        bar(height*2/3,std::min(1.0,text.utf8.size()/64.0),.26f,.58f,.96f);
        bar(height/3,hasImported?std::min(1.0,imported.size()/32.0):0,.10f,.82f,.58f);
        bar(0,text.composing||host.busy()?.95:.25,.97f,.67f,.22f);
        glDisable(GL_SCISSOR_TEST);
        if(glGetError()!=GL_NO_ERROR){
            host.stop();window.destroy();status("failed","GL error");return false;
        }
    }
    ++frames;
    EM_ASM({
        const d=document.documentElement.dataset;
        d.frames=$0;d.textSize=$1;d.textHash=$2>>>0;d.composing=$3;d.tooLarge=$4;d.revision=$5;d.busy=$6;d.hasImported=$7;
        document.getElementById('text-metrics').textContent=$4?'Text exceeds 64 KiB':$1+' UTF-8 bytes · '+($3?'IME composing':'Committed text');
        document.getElementById('busy').textContent=$6?'Operation pending':'Ready';
        document.getElementById('download-file').disabled=!$7||!!$6;
        for(const id of ['copy','paste','import','download-text'])document.getElementById(id).disabled=!!$6;
        if($3||$4){document.getElementById('copy').disabled=true;document.getElementById('download-text').disabled=true;}
    },frames,static_cast<int>(text.utf8.size()),fingerprint(text.utf8),static_cast<int>(text.composing),
       static_cast<int>(text.tooLarge),static_cast<int>(text.revision),static_cast<int>(host.busy()),static_cast<int>(hasImported));
    status("running","WebGL 2 active · browser host attached");
    return true;
}
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_read(){return host.requestClipboardRead();}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_copy(){
    const auto& text=host.pollText();
    return !text.composing&&!text.tooLarge&&host.requestClipboardWrite(text.utf8);
}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_import(){return host.requestImport();}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_download_text(){
    const auto& text=host.pollText();
    if(text.composing||text.tooLarge)return false;
    return host.requestDownload("fuhgl-note.txt",{text.utf8.begin(),text.utf8.end()});
}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_download_file(){
    return hasImported&&host.requestDownload("fuhgl-roundtrip.bin",imported);
}
EMSCRIPTEN_KEEPALIVE int fuhgl_demo_host_restart(){
    host.stop();return host.start();
}
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_host_stop(){window.setShouldClose(true);}
}
int main(){
    window.setCloseCallback([]{contextLost=true;});
    if(!window.create("FuhGLCore – Browser host",640,360)){
        status("unsupported","WebGL 2 unavailable");return 1;
    }
    if(!host.start()||!loop.start(frame)){
        host.stop();window.destroy();status("failed","Could not attach host");return 1;
    }
    return 0;
}
