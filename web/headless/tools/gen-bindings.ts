// node tools/gen-bindings.ts [catalogue.json] [out.ts]
// Default input: game_files/lua_api.json (write it with
// `.venv/bin/python -I tools/lua_api_scan.py --json`); default output:
// src/bindings.generated.ts. Prints counts only.
import { readFileSync, writeFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { generate, type Catalogue } from "../src/gen.ts";

const root = (p: string) => fileURLToPath(new URL(p, import.meta.url));
const input = process.argv[2] ?? root("../../../game_files/lua_api.json");
const output = process.argv[3] ?? root("../src/bindings.generated.ts");
const cat = JSON.parse(readFileSync(input, "utf8")) as Catalogue;
writeFileSync(output, generate(cat));
console.log(`wrote ${output}: ${cat.bindings.length} bindings, ${cat.constants.length} constants`);
