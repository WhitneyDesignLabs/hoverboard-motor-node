// Build the node board from its source: circuit.json, Gerbers + drill (zip), KiCad board. Node 20+:
//   npx tsx build.tsx <board>.circuit.tsx <out dir>
import { RootCircuit } from "tscircuit"
import { convertCircuitJsonToGerberFiles } from "circuit-json-to-gerber"
import { CircuitJsonToKicadPcbConverter } from "circuit-json-to-kicad"
import fs from "node:fs"
import path from "node:path"
import { pathToFileURL } from "node:url"

const [src, out] = process.argv.slice(2)
if (!src || !out) { console.error("usage: npx tsx build.tsx <board>.circuit.tsx <out dir>"); process.exit(2) }
fs.mkdirSync(out, { recursive: true })
// the source is copied next to this script first, so it is compiled with this folder's tsconfig and packages
const copy = path.join(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, "$1")), "out-src", path.basename(src))
fs.mkdirSync(path.dirname(copy), { recursive: true })
fs.copyFileSync(src, copy)
const Board = (await import(pathToFileURL(copy).href)).default
const circuit = new RootCircuit()
circuit.add(<Board />)
await circuit.renderUntilSettled()
const cj = circuit.getCircuitJson()
const errs = cj.filter((e: any) => /error/.test(e.type))
fs.writeFileSync(path.join(out, "circuit.json"), JSON.stringify(cj, null, 1))
const files = convertCircuitJsonToGerberFiles(cj)
for (const [n, c] of Object.entries(files)) fs.writeFileSync(path.join(out, n), c as string)
const kc = new CircuitJsonToKicadPcbConverter(cj as any)
kc.runUntilFinished()
fs.writeFileSync(path.join(out, "board.kicad_pcb"), kc.getOutputString())
console.log(`built ${src}: ${cj.length} elements, ${cj.filter((e: any) => e.type === "pcb_trace").length} traces, ` +
  `${cj.filter((e: any) => e.type === "pcb_via").length} vias, ${errs.length} error elements; files: ${Object.keys(files).join(" ")} board.kicad_pcb`)
for (const e of errs.slice(0, 10)) console.log("  ", e.type, e.message ?? "")
