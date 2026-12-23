// The runtime reads every switch with getenv (RECOMP_*, DAH_*): hand node's
// environment to the module, as a native process inherits it.
Module.preRun = Module.preRun || [];
Module.preRun.push(() => { for (const [k, v] of Object.entries(process.env)) ENV[k] = v; });
