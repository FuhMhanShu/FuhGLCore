#include "../../src/platform/web_host_detail.hpp"
#include <cstdlib>
#include <iostream>

using namespace fuhgl::web;
using namespace fuhgl::web::detail;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " #condition << " at " << __LINE__ << '\n'; return EXIT_FAILURE; } } while (false)

int main(){
    CHECK(validUtf8(""));
    CHECK(validUtf8(u8"Grüße 世界 🎮 é"));
    CHECK(validUtf8(std::string_view("a\0b",3)));
    CHECK(!validUtf8("\xc0\xaf")); // overlong
    CHECK(!validUtf8("\xe0\x80\x80"));
    CHECK(!validUtf8("\xed\xa0\x80")); // surrogate
    CHECK(!validUtf8("\xf4\x90\x80\x80")); // above Unicode
    CHECK(!validUtf8("\xf0\x9f\x8e")); // truncated
    CHECK(!validUtf8("\x80"));
    CHECK(validDownloadName(u8"Level 世界.fuh"));
    CHECK(!validDownloadName("../level.fuh")&&!validDownloadName("C:\\level.fuh"));
    CHECK(!validDownloadName("..")&&!validDownloadName("bad\nname"));
    CHECK(!validDownloadName(std::string(256,'a'))&&!validDownloadName("a."));
    TextSnapshot snapshot;
    updateTextSnapshot(snapshot,u8"中",true,false);
    CHECK(snapshot.composing&&snapshot.utf8==u8"中"&&snapshot.revision==1);
    updateTextSnapshot(snapshot,u8"中",true,false);
    CHECK(snapshot.revision==1);
    updateTextSnapshot(snapshot,u8"中",false,false);
    CHECK(!snapshot.composing&&snapshot.revision==2);
    updateTextSnapshot(snapshot,"ignored",false,true);
    CHECK(snapshot.tooLarge&&snapshot.utf8.empty()&&snapshot.revision==3);
    updateTextSnapshot(snapshot,"",false,false);
    CHECK(!snapshot.tooLarge&&snapshot.revision==4);
    std::cout<<"Unicode validation, safe download names and text revisions passed\n";
}
