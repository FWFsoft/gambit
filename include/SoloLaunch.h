#pragma once

// Starting a second client for Solo with AI (not built for the browser).
// Returns true once the new process has started; the caller then closes
// its own window. False if it could not start.
bool startSoloClient();

// The same for Training from the lobby (--embedded --training).
bool startTrainingClient();
