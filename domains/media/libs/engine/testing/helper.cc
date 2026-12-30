#include "domains/media/libs/engine/helper.h"

// A program that is only what an app is when it starts itself.
int main(int argc, char** argv) { return engine::Help(argc, argv).value_or(1); }
