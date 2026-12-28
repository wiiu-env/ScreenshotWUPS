#include "sd_save.h"
#include <cassert>
#include <filesystem>
#include <unistd.h>
namespace fs = std::filesystem;
int main() {
    char home[] = "/tmp/rc2-files-XXXXXX";
    assert(mkdtemp(home));
    std::string root(home), title = root+"/wiiu/screenshots/game", day = title+"/2026-12-25";
    int64_t tick=0;
    auto now=[&](){return ++tick;};
    Discord::CaptureTiming t{};
    auto save=[&](const std::string &dir) {
        t={};
        auto *f=ScreenshotSD::openPicture(dir+"/TV.png",t,now);
        assert(f && fputc(42,f)==42 && !fclose(f));
        assert(fs::file_size(dir+"/TV.png")==1);
        assert(t.firstOpenMs==1 && t.opened-t.encoding==t.firstOpenMs+t.dirMs+t.retryOpenMs);
    };
    save(day);
    assert(t.newDir && t.folders[3].attempted && !t.folders[3].error);
    for(int i=0;i<3;i++)assert(t.folders[i].error==ENOENT && t.folders[i].retried && !t.folders[i].retryError);
    save(day);
    assert(!t.newDir && !t.folders[0].attempted && !t.dirMs && !t.retryOpenMs);
    save(title+"/2026-12-26");
    assert(t.newDir && !t.folders[0].error && !t.folders[0].checked && !t.folders[1].attempted);
    fs::remove_all(title);
    save(day);
    assert(t.newDir && t.folders[0].retried && !t.folders[1].error && !t.folders[2].attempted);
    fs::remove_all(day);
    save(day);
    assert(t.newDir && !t.folders[0].retried && !t.folders[1].attempted);
    t={};
    assert(!ScreenshotSD::openPicture(day+"/TV.png/x.png",t,now));
    assert(fs::file_size(day+"/TV.png")==1);
    t={};
    assert(!ScreenshotSD::openPicture(root+"/a/b/c/d/e/f.png",t,now));
    assert(!fs::exists(root+"/a"));
    fs::remove_all(root);
    puts("7 filesystem cases passed");
}
