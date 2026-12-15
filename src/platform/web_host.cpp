#include <fuhgl/web_host.hpp>
#include "web_host_detail.hpp"
#include <emscripten.h>
#include <array>

namespace {
// The session is a JS object identity, not merely a raw WASM address. Async
// completions compare identity so an old promise cannot publish into a later
// instance even if the C++ allocator reuses its address.
EM_JS(int, attachHost, (void* owner), {
    const textarea = document.querySelector('#fuhgl-text');
    if (!(textarea instanceof HTMLTextAreaElement) || Module.fuhglHostSession) return 0;
    const session = { owner, textarea, composing: false, pending: false, result: null,
        listeners: [], picker: null, textValue: null, textBytes: null,
        encoder: new TextEncoder(), decoder: new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}) };
    Module.fuhglHostSession = session;
    const on = (target, type, listener) => {
        target.addEventListener(type,listener);
        session.listeners.push([target,type,listener]);
    };
    on(textarea,'compositionstart',()=>{session.composing=true;});
    on(textarea,'compositionend',()=>{session.composing=false;});
    on(textarea,'blur',()=>{session.composing=false;});
    session.finish = (operation,status,bytes=null,filename='') => {
        if (Module.fuhglHostSession !== session || !session.pending || session.result) return;
        session.result={operation,status,bytes:bytes||new Uint8Array(0),name:session.encoder.encode(filename)};
    };
    session.errorStatus = error => error && ['NotAllowedError','SecurityError'].includes(error.name) ? 3 : 6;
    session.removePicker = () => { if(session.picker){session.picker.remove();session.picker=null;} };
    return 1;
});
EM_JS(void, detachHost, (void* owner), {
    const session=Module.fuhglHostSession;
    if(!session||session.owner!==owner)return;
    Module.fuhglHostSession=null;
    for(const [target,type,listener] of session.listeners)target.removeEventListener(type,listener);
    session.removePicker();
    session.result=null;
});
EM_JS(int, hostReadText, (void* owner, char* output, int capacity, int* composing), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner)return -1;
    HEAP32[composing>>2]=s.composing?1:0;
    const value=s.textarea.value;
    if(value!==s.textValue){
        s.textValue=value;
        s.textBytes=value.length>capacity?null:s.encoder.encode(value);
    }
    if(!s.textBytes||s.textBytes.length>capacity)return -2;
    HEAPU8.set(s.textBytes,output);
    return s.textBytes.length;
});
EM_JS(int, hostSetText, (void* owner, const char* text, int length), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||s.composing)return 0;
    try{
        s.textarea.value=s.decoder.decode(HEAPU8.subarray(text,text+length));
        return 1;
    }catch(_){return 0;}
});
EM_JS(int, hostBusy, (void* owner), {
    const s=Module.fuhglHostSession;
    return s&&s.owner===owner&&s.pending?1:0;
});
EM_JS(int, hostLocalError, (void* owner, int operation, int status), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||s.pending)return 0;
    s.pending=true;
    s.finish(operation,status);
    return 1;
});
EM_JS(int, hostClipboard, (void* owner, int operation, const char* data, int length, int limit), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||s.pending)return 0;
    s.pending=true;
    try{
        const clipboard=navigator.clipboard;
        const method=operation===0?'readText':'writeText';
        if(!clipboard||typeof clipboard[method]!=='function'){s.finish(operation,2);return 1;}
        // Copy caller-owned WASM bytes before any asynchronous boundary.
        const promise=operation===0?clipboard.readText():clipboard.writeText(s.decoder.decode(HEAPU8.subarray(data,data+length)));
        Promise.resolve(promise).then(value=>{
            if(Module.fuhglHostSession!==s)return;
            if(operation!==0){s.finish(operation,0);return;}
            if(typeof value!=='string'){s.finish(operation,6);return;}
            if(value.length>limit){s.finish(operation,4);return;}
            const bytes=s.encoder.encode(value);
            if(bytes.length>limit){s.finish(operation,4);return;}
            s.finish(operation,0,bytes);
        },error=>s.finish(operation,s.errorStatus(error)));
    }catch(error){s.finish(operation,s.errorStatus(error));}
    return 1;
});
EM_JS(int, hostImport, (void* owner, int limit), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||s.pending)return 0;
    s.pending=true;
    try{
        if(navigator.userActivation&&!navigator.userActivation.isActive){s.finish(2,3);return 1;}
        const picker=document.createElement('input');
        picker.type='file';picker.hidden=true;picker.multiple=false;
        // A browser without the standard cancel event would otherwise leave
        // the one-operation slot busy indefinitely when selection is cancelled.
        if(!('oncancel' in picker)){s.finish(2,2);return 1;}
        s.picker=picker;
        picker.addEventListener('cancel',()=>{s.removePicker();s.finish(2,1);},{once:true});
        picker.addEventListener('change',()=>{
            const file=picker.files&&picker.files[0];
            s.removePicker();
            if(!file){s.finish(2,1);return;}
            if(file.size>limit){s.finish(2,4);return;}
            // Browser-selected basename; never expose or accept a local path.
            if(s.encoder.encode(file.name).length>1024){s.finish(2,5);return;}
            Promise.resolve().then(()=>file.arrayBuffer()).then(buffer=>{
                if(Module.fuhglHostSession!==s)return;
                if(buffer.byteLength>limit){s.finish(2,4);return;}
                s.finish(2,0,new Uint8Array(buffer),file.name);
            },error=>s.finish(2,s.errorStatus(error)));
        },{once:true});
        document.body.appendChild(picker);
        picker.click(); // synchronously within the caller's trusted gesture
    }catch(error){s.removePicker();s.finish(2,s.errorStatus(error));}
    return 1;
});
EM_JS(int, hostDownload, (void* owner, const char* name, int nameLength, const unsigned char* data, int length), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||s.pending)return 0;
    s.pending=true;
    let url=null, link=null;
    try{
        if(navigator.userActivation&&!navigator.userActivation.isActive){s.finish(3,3);return 1;}
        const filename=s.decoder.decode(HEAPU8.subarray(name,name+nameLength));
        if(typeof URL.createObjectURL!=='function'){s.finish(3,2);return 1;}
        // Blob owns a copy, so no reference to caller/WASM memory survives.
        const blob=new Blob([HEAPU8.slice(data,data+length)],{type:'application/octet-stream'});
        url=URL.createObjectURL(blob);
        link=document.createElement('a');
        link.hidden=true;link.href=url;link.download=filename;
        document.body.appendChild(link);
        link.click();
        s.finish(3,0,null,filename); // request made, not a filesystem acknowledgement
    }catch(error){s.finish(3,s.errorStatus(error));}
    finally{
        if(link)link.remove();
        if(url){const created=url;setTimeout(()=>URL.revokeObjectURL(created),30000);}
    }
    return 1;
});
EM_JS(int, hostResultInfo, (void* owner, int* info), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||!s.result)return 0;
    const r=s.result,index=info>>2;
    HEAP32[index]=r.operation;HEAP32[index+1]=r.status;
    HEAP32[index+2]=r.bytes.length;HEAP32[index+3]=r.name.length;
    return 1;
});
EM_JS(int, hostTakeResult, (void* owner, unsigned char* bytes, char* name), {
    const s=Module.fuhglHostSession;
    if(!s||s.owner!==owner||!s.result)return 0;
    const r=s.result;
    if(r.bytes.length)HEAPU8.set(r.bytes,bytes);
    if(r.name.length)HEAPU8.set(r.name,name);
    s.result=null;s.pending=false;
    return 1;
});
} // namespace

namespace fuhgl::web {
struct HostServices::Impl {
    bool active=false;
    TextSnapshot text;
    std::array<char,maxTextBytes> textBuffer{};
};
HostServices::HostServices():impl_(std::make_unique<Impl>()){}
HostServices::~HostServices(){stop();}
bool HostServices::start(){
    if(impl_->active)return false;
    impl_->text={};
    impl_->active=attachHost(impl_.get())!=0;
    return impl_->active;
}
void HostServices::stop(){
    if(impl_->active)detachHost(impl_.get());
    impl_->active=false;
    impl_->text={};
}
bool HostServices::isActive()const{return impl_->active;}
const TextSnapshot& HostServices::pollText(){
    if(!impl_->active)return impl_->text;
    int composing=0;
    const int size=hostReadText(impl_.get(),impl_->textBuffer.data(),
        static_cast<int>(impl_->textBuffer.size()),&composing);
    if(size>=0&&static_cast<std::size_t>(size)<=maxTextBytes)
        detail::updateTextSnapshot(impl_->text,{impl_->textBuffer.data(),static_cast<std::size_t>(size)},composing!=0,false);
    else if(size==-2)detail::updateTextSnapshot(impl_->text,{},composing!=0,true);
    return impl_->text;
}
bool HostServices::setText(std::string_view utf8){
    return impl_->active&&utf8.size()<=maxTextBytes&&detail::validUtf8(utf8)&&
        hostSetText(impl_.get(),utf8.data(),static_cast<int>(utf8.size()))!=0;
}
bool HostServices::busy()const{return impl_->active&&hostBusy(impl_.get())!=0;}
bool HostServices::requestClipboardRead(){
    return impl_->active&&hostClipboard(impl_.get(),0,nullptr,0,static_cast<int>(maxTextBytes))!=0;
}
bool HostServices::requestClipboardWrite(std::string_view utf8){
    if(!impl_->active)return false;
    if(utf8.size()>maxTextBytes)return hostLocalError(impl_.get(),1,4)!=0;
    if(!detail::validUtf8(utf8))return hostLocalError(impl_.get(),1,5)!=0;
    return hostClipboard(impl_.get(),1,utf8.data(),static_cast<int>(utf8.size()),static_cast<int>(maxTextBytes))!=0;
}
bool HostServices::requestImport(){
    return impl_->active&&hostImport(impl_.get(),static_cast<int>(maxFileBytes))!=0;
}
bool HostServices::requestDownload(std::string_view filename,const std::vector<std::uint8_t>& bytes){
    if(!impl_->active)return false;
    if(bytes.size()>maxFileBytes)return hostLocalError(impl_.get(),3,4)!=0;
    if(!detail::validDownloadName(filename))return hostLocalError(impl_.get(),3,5)!=0;
    return hostDownload(impl_.get(),filename.data(),static_cast<int>(filename.size()),
        bytes.data(),static_cast<int>(bytes.size()))!=0;
}
std::optional<HostResult> HostServices::pollResult(){
    if(!impl_->active)return std::nullopt;
    int info[4]{};
    if(!hostResultInfo(impl_.get(),info))return std::nullopt;
    // The bridge only publishes bounded, checked sizes and enum values.
    if(info[0]<0||info[0]>3||info[1]<0||info[1]>6||info[2]<0||
       static_cast<std::size_t>(info[2])>maxFileBytes||info[3]<0||info[3]>1024){
        // Internal bridge invariant failure: drop session rather than trusting lengths.
        stop();
        return std::nullopt;
    }
    HostResult result;
    result.operation=static_cast<HostOperation>(info[0]);
    result.status=static_cast<HostStatus>(info[1]);
    result.bytes.resize(static_cast<std::size_t>(info[2]));
    result.filename.resize(static_cast<std::size_t>(info[3]));
    if(!hostTakeResult(impl_.get(),result.bytes.data(),result.filename.data()))return std::nullopt;
    return result;
}
} // namespace fuhgl::web
