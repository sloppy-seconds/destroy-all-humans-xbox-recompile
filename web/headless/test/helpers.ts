// Test helpers: an engine on MockVM with synthetic scripts (no game content).
import { Engine, type CallRecord } from "../src/engine.ts";
import { MapScriptSource } from "../src/scripts.ts";
import { MockVM } from "../src/vm.ts";

export interface Rig { engine: Engine; vms: MockVM[]; log: CallRecord[]; scripts: MapScriptSource; vm(): MockVM }

/** `ignitions`: group -> what its ignition does on the MockVM */
export function rig(ignitions: Record<string, (vm: MockVM) => void> = { "startup/e": () => {} }): Rig {
  const scripts = new MapScriptSource();
  for (const g of Object.keys(ignitions)) scripts.add(g, "ignition", new Uint8Array([0x1b, 0x4c]));
  const vms: MockVM[] = [];
  const log: CallRecord[] = [];
  let current = "";
  const engine = new Engine({
    scripts, logger: (r) => log.push(r),
    createVM: () => {
      const vm = new MockVM();
      vm.chunks.set("=CopyTable", () => {});
      vm.chunks.set("ignition", (v) => ignitions[current]?.(v));
      vms.push(vm);
      return vm;
    },
  });
  const enter = engine.enter.bind(engine);
  engine.enter = async (g: string) => { current = g; return enter(g); };
  return { engine, vms, log, scripts, vm: () => vms[vms.length - 1] };
}

/** an engine already in game mode (the gameplay bindings installed) */
export async function gameRig(): Promise<Rig> {
  const r = rig({ "startup/e": () => {} });
  await r.engine.enter("startup/e");
  r.engine.install("game");
  return r;
}

/** the farm's player character record (type 0x1D9D48EC, name 0xADAE0249) as the disc
 *  has it: +0x70 {60, 0}, +0x2A0 10, +0x2A8 {20, 0}; test/health-disc.test.ts checks it */
export const FARM_PLAYER_CHARACTER = { health: [60, 0], fallSpeed: 10, fallDamage: [20, 0] } as const;
/** the weapon record the farm's first on-foot alien weapon uses (name 0x79C3DE30, read
 *  through the weapon object's +0x10 in the running game): +0x40 0.25, +0x44 0.6, +0x48 1 */
export const FARM_ZAP = { drainPerSec: 0.25, rechargePerSec: Math.fround(0.6), powerToStart: 1 } as const;
