#pragma once

#include <string>

// Starting a second client for Solo with AI (not built for the browser).
// Returns true once the new process has started; the caller then closes
// its own window. False if it could not start.
bool startSoloClient();

// The same for Training from the lobby (--embedded --training).
bool startTrainingClient();

// A hero's tutorial (--embedded --hero-tutorial), for settings' lastHero.
bool startTutorialClient();

// And for Direct, once the saved host has answered: a client that joins it
// (--direct <address>, address as "host" or "host:port").
// `password`: for a host that has one. It reaches the new client through its
// environment, not its arguments.
bool startDirectClient(const std::string& address,
                       const std::string& password = std::string());
