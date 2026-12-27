#include <dlfcn.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

namespace {

// What a host does with the finished .vst3, twice: hosts scan, unload and load
// again, and a plug-in that leaves something behind crashes them there.
TEST(BundleTest, LoadsAndUnloads) {
  const std::string path = std::string(std::getenv("BUNDLE")) + "/Contents/x86_64-linux/" +
                           std::getenv("PRODUCT") + ".so";
  for (int i = 0; i < 2; ++i) {
    void* const library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    ASSERT_NE(library, nullptr) << dlerror();
    const auto enter = reinterpret_cast<bool (*)(void*)>(dlsym(library, "ModuleEntry"));
    const auto factory = reinterpret_cast<void* (*)()>(dlsym(library, "GetPluginFactory"));
    const auto exit = reinterpret_cast<bool (*)()>(dlsym(library, "ModuleExit"));
    ASSERT_TRUE(enter != nullptr && factory != nullptr && exit != nullptr);
    EXPECT_TRUE(enter(library));
    EXPECT_NE(factory(), nullptr);
    EXPECT_TRUE(exit());
    EXPECT_EQ(dlclose(library), 0);
  }
}

}  // namespace
