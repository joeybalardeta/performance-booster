#pragma once
#include <string>

class Monitor;

/* Name-free detection of a running game.
 *
 * This is policy, not drawing, and it runs in the tray path where no UI exists
 * at all - so it lives here rather than inside the UI layer.
 *
 * There is no API that says "a game is running", and a hard-coded list of game
 * executables would be obsolete the day it shipped. Instead the foreground
 * process is judged by how it behaves: anything already known to be something
 * else is rejected, and what remains has to look like a game is presenting -
 * exclusive-fullscreen Direct3D, borderless fullscreen while the GPU is under
 * real load, or Steam reporting a game running.
 *
 * Per-process GPU attribution was evaluated for this and rejected: on Windows,
 * NVML lists nearly every compositing window as a graphics process, so it does
 * not discriminate. Whole-GPU utilisation, used below, is reliable. */
namespace gamedetect {

/* PID that owns the foreground window (0 if there is none). The boost never
 * suspends this process - it is the game, or whatever the user is looking at. */
unsigned long foregroundPid();

/* Lower-case exe name of the foreground process when it looks like a game,
 * "" otherwise. */
std::string foregroundGame(const Monitor& mon);

/* The individual signals, exposed so the UI can explain *why* something was
 * detected rather than just asserting it. */
bool exclusiveFullscreenActive();
bool steamGameRunning();

} /* namespace gamedetect */
