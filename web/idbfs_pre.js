// The player's save in the browser (include/PlayerProfile.h).
//
// IDBFS keeps a folder in the browser's IndexedDB. Mount it at /persist and
// load what IndexedDB holds BEFORE main runs (the run dependency holds the
// start back until the load is done). The game writes /persist/profile.json
// and calls FS.syncfs(false, ...) after each write to flush it back.
//
// Clearing the site's data in the browser resets the player's progress.
// If IndexedDB is unavailable (some private windows), the game still runs on
// an in-memory /persist and simply forgets at reload.
Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(function () {
  try {
    FS.mkdir('/persist');
    FS.mount(IDBFS, {}, '/persist');
  } catch (e) {
    console.warn('profile: could not mount IDBFS', e);
    return;
  }
  addRunDependency('gambit-profile-load');
  FS.syncfs(true, function (err) {
    if (err) console.warn('profile: could not read saved progress', err);
    removeRunDependency('gambit-profile-load');
  });
});
