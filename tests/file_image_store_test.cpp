// Native tests of the image store in a folder (components/zilloscope_web/file_image_store.h), the simulator's: an image
// written in pieces, its file byte for byte the device's .zsi, read back after the store is opened again; the list
// newest first; an image half written forgotten (abort, or left as .part at the next open); taken out and put
// back; the capacity, given back by a replaced or removed image; refused reads (unknown id, another size); a folder
// that cannot be read.
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../components/zilloscope_web/file_image_store.h"

using zilloscope::FileImageStore;
using zilloscope::StoredImageInfo;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

using Bytes = std::vector<uint8_t>;

StoredImageInfo info(const std::string &id, uint32_t saved, const std::string &name) {
  StoredImageInfo out;
  out.id = id;
  out.saved = saved;
  out.name = name;
  return out;
}

// Writes an image of `length` bytes of `fill`, in pieces of 100.
bool save(FileImageStore &store, const StoredImageInfo &image, size_t length, uint8_t fill) {
  if (!store.begin(image, length))
    return false;
  const Bytes pixels(length, fill);
  for (size_t at = 0; at < length; at += 100)
    if (!store.append(pixels.data() + at, std::min<size_t>(100, length - at)))
      return false;
  return store.commit();
}

Bytes file_bytes(const std::string &path) {
  Bytes out;
  FILE *file = std::fopen(path.c_str(), "rb");
  if (file == nullptr)
    return out;
  int c;
  while ((c = std::fgetc(file)) != EOF)
    out.push_back(uint8_t(c));
  std::fclose(file);
  return out;
}

bool file_exists(const std::string &path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

void remove_folder(const std::string &folder) {
  if (DIR *dir = opendir(folder.c_str())) {
    while (struct dirent *entry = readdir(dir)) {
      const std::string name = entry->d_name;
      if (name != "." && name != "..")
        std::remove((folder + "/" + name).c_str());
    }
    closedir(dir);
  }
  rmdir(folder.c_str());
}

void test_save_reopen(const std::string &folder) {
  {
    FileImageStore store(folder, 100000);
    check(store.open(), "open an empty folder");
    check(store.list().empty(), "nothing there at first");
    check(save(store, info("a1", 1000, "first"), 250, 0x11), "save a1");
    check(save(store, info("b2", 3000, "second"), 300, 0x22), "save b2");
    check(save(store, info("c3", 2000, ""), 120, 0x33), "save c3, without a name");
    const auto list = store.list();
    check(list.size() == 3 && list[0].id == "b2" && list[1].id == "c3" && list[2].id == "a1", "newest first");
    check(store.used() == (9 + 5 + 250) + (9 + 6 + 300) + (9 + 120), "used: the files' bytes");
    check(store.total() == 100000, "total: the capacity");
  }
  // The device's file, byte for byte: "ZSI1", saved u32 little endian, the name's length and bytes, the pixels.
  const Bytes file = file_bytes(folder + "/a1.zsi");
  Bytes expected = {'Z', 'S', 'I', '1', 0xE8, 0x03, 0, 0, 5, 'f', 'i', 'r', 's', 't'};
  expected.insert(expected.end(), 250, 0x11);
  check(file == expected, "a1.zsi as the device writes it");

  FileImageStore again(folder, 100000);
  check(again.open(), "open again");
  const auto list = again.list();
  check(list.size() == 3 && list[0].id == "b2" && list[0].name == "second" && list[0].saved == 3000 &&
            list[0].length == 300,
        "the images are still there after a new open");
  Bytes out = {0xAA};
  check(again.read("b2", 300, out) && out.size() == 301 && out[0] == 0xAA && out[1] == 0x22 && out[300] == 0x22,
        "read appends the pixels");
  check(!again.read("b2", 299, out) && out.size() == 301, "another size: refused, nothing appended");
  check(!again.read("zz", 300, out), "unknown id: refused");
  check(again.remove("c3") && !again.exists("c3") && !file_exists(folder + "/c3.zsi"), "remove deletes the file");
  check(!again.remove("c3"), "remove twice: refused");
  check(again.used() == (9 + 5 + 250) + (9 + 6 + 300), "used after a remove");
}

void test_half_written(const std::string &folder) {
  FileImageStore store(folder, 100000);
  check(store.open(), "open");
  const size_t before = store.list().size();
  check(store.begin(info("p1", 5000, "partial"), 200), "begin");
  const Bytes some(50, 0x44);
  check(store.append(some.data(), some.size()), "append some");
  check(!store.commit(), "commit before the end: refused");
  check(!store.append(Bytes(151, 0).data(), 151), "append past the end: refused");
  store.abort();
  check(!file_exists(folder + "/.part") && store.list().size() == before && !store.exists("p1"), "abort forgets it");

  // A .part left behind (the simulator stopped mid upload): gone at the next open.
  check(store.begin(info("p2", 5000, "left"), 200), "begin another");
  check(store.append(some.data(), some.size()), "append");
  FileImageStore other(folder, 100000);
  check(other.open() && !file_exists(folder + "/.part") && !other.exists("p2"), "a .part is forgotten at open");
}

// A volume taken out (the simulator's card): nothing listed nor written, the writing forgotten; back, its folder read
// again.
void test_taken_out(const std::string &folder) {
  FileImageStore store(folder, 100000);
  check(store.open() && save(store, info("k1", 10, "kept"), 100, 5), "taken out: an image");
  check(store.begin(info("k2", 20, "cut"), 100), "taken out: a writing begun");
  store.set_available(false);
  check(!store.available() && store.list().empty() && !store.exists("k1") && store.used() == 0, "taken out: empty");
  check(!file_exists(folder + "/.part"), "taken out: the writing forgotten");
  check(!store.begin(info("k3", 30, "no"), 100), "taken out: nothing written");
  Bytes out;
  check(!store.read("k1", 100, out) && !store.remove("k1"), "taken out: nothing read nor removed");
  store.set_available(true);
  check(store.available() && store.list().size() == 1 && store.exists("k1") && store.used() == 9 + 4 + 100,
        "put back: its images again");
}

void test_capacity(const std::string &folder) {
  FileImageStore store(folder, 1000);
  check(store.open(), "open");
  check(save(store, info("x", 1, "x"), 500, 1), "save x");
  check(!store.begin(info("y", 2, "y"), 500), "no room for y");
  check(save(store, info("x", 3, "x"), 900, 2), "x replaced by a larger x: its room comes back");
  check(store.list().size() == 1 && store.list()[0].saved == 3 && store.used() == 9 + 1 + 900, "one x, the new one");
  check(store.remove("x") && store.used() == 0, "removed: room back");
  check(save(store, info("y", 4, "y"), 900, 3), "now y fits");
}

}  // namespace

// An icon of the tiles mode (storage_icons.h): its header "ZSF1", told apart from an image's after a reopen.
void test_icon(const std::string &folder) {
  {
    FileImageStore store(folder, 100000);
    StoredImageInfo icon = info("i1", 30, "my_logo");
    icon.icon = true;
    check(store.open() && save(store, icon, 250, 9) && save(store, info("p1", 31, "picture"), 300, 4), "icon: kept");
  }
  const Bytes head = file_bytes(folder + "/i1.zsi");
  check(head.size() == 9 + 7 + 250 && std::string(head.begin(), head.begin() + 4) == "ZSF1", "icon: its header ZSF1");
  const Bytes picture = file_bytes(folder + "/p1.zsi");
  check(picture.size() > 4 && std::string(picture.begin(), picture.begin() + 4) == "ZSI1", "icon: an image's still ZSI1");
  FileImageStore store(folder, 100000);
  check(store.open() && store.list().size() == 2, "icon: reopened");
  for (const StoredImageInfo &entry : store.list())
    check(entry.icon == (entry.id == "i1") && entry.length == (entry.icon ? 250u : 300u), "icon: its kind and length read back");
  Bytes out;
  check(store.read("i1", 250, out) && out.size() == 250 && out[0] == 9, "icon: its file read back");
}

int main() {
  char pattern[] = "/tmp/zs_file_store_XXXXXX";
  const char *made = mkdtemp(pattern);
  if (made == nullptr) {
    std::printf("FAIL no temporary folder\n");
    return 1;
  }
  const std::string base = made;
  const std::string folder = base + "/flash";
  mkdir(folder.c_str(), 0700);
  test_save_reopen(folder);
  test_half_written(folder);
  remove_folder(folder);
  mkdir(folder.c_str(), 0700);
  test_taken_out(folder);
  remove_folder(folder);
  mkdir(folder.c_str(), 0700);
  test_capacity(folder);
  remove_folder(folder);
  mkdir(folder.c_str(), 0700);
  test_icon(folder);
  remove_folder(folder);
  rmdir(base.c_str());

  FileImageStore missing(base + "/none", 1000);
  check(!missing.open(), "a missing folder: open refused");

  std::printf("file image store: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
