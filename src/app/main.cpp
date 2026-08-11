// The entry point.
//
// Deliberately almost empty. Everything the device does is assembled in
// DeviceRuntime; this hands control to it and never gets it back. A firmware
// whose main function contains logic is a firmware where the order of start-up
// is decided by where someone happened to add a line.

#include "hidswitch/app/DeviceRuntime.hpp"

int main() {
    hidswitch::app::DeviceRuntime::instance().run();
}
