// Signed remote updates (5 Dec; docs/remote-updates.md): this core's bootloader has rollback switched on, but
// the core marks every new image as good at start-up unless the sketch asks it to wait. Returning true here
// leaves a new image on trial, so a crash or restart before fwConfirm() (phone_selftest.ino) brings the
// previous version back. In its own .cpp file because the Arduino build would mangle extern "C" in the .ino.
extern "C" bool verifyRollbackLater() { return true; }
