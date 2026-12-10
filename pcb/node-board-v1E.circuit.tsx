// Hoverboard node board v1 draft D (7 Dec 2026) - C + hybrid castellated ESP32 pads, B + RioRand hole pattern, pluggable terminal, XH sensor headers, servo header.
// Proven on the breadboard: speed, DIR, BRAKE through U1 (breadboard node tests, 6 Dec 2026, firmware node-test v1.5).
// Outline = RioRand ZS-X11H size (44.9 x 62.9). Holes 56.8 x 36.5 centre to centre (measured 7 Dec: 56.78 long, 36 to 37 short), 3.6 mm for M3 with slop.
const W = 44.9, H = 62.9
const espL = { pin1: "TX", pin2: "RX", pin3: "IO1", pin4: "IO2", pin5: "IO3", pin6: "IO4", pin7: "IO5", pin8: "IO6", pin9: "IO7" }
const espR = { pin1: "V5", pin2: "GND", pin3: "V3", pin4: "IO13", pin5: "IO12", pin6: "IO11", pin7: "IO10", pin8: "IO9", pin9: "IO8" }

// THE NETLIST: net name -> every pin on it.  BL / BR = breakout rows beside the ESP32 (every pin brought out).
const nets: Record<string, string[]> = {
  GND: ["ESPR.GND", "BR.pin2", "U1.pin4", "U1.pin7", "U1.pin10", "C1.pin2", "R1.pin2", "R2.pin2", "R3.pin2", "R4.pin2",
        "LK1.pin2", "JRIO.pin2", "JRIO.pin3", "JRIOB.pin2", "JRIOB.pin3", "JA.pin3", "JB.pin3", "JS.pin3", "JCAN.pin2", "JX.pin2", "JT.pin1", "JP.pin2"],
  V3: ["ESPR.V3", "BR.pin3", "JA.pin2", "JB.pin2", "JCAN.pin1", "JX.pin1", "JT.pin3", "R5.pin2", "R6.pin2"],
  V5RIO: ["JRIO.pin1", "JRIOB.pin1", "U1.pin14", "U1.pin13", "U1.pin12", "C1.pin1", "D1.pin1"],
  V5EXT: ["JP.pin1", "D2.pin1", "JS.pin2"],
  V5ESP: ["D1.pin2", "D2.pin2", "ESPR.V5", "BR.pin1"],
  OE1: ["U1.pin1", "LK1.pin1"],
  TXD: ["ESPL.TX", "BL.pin1"],
  RXD: ["ESPL.RX", "BL.pin2"],
  IO1: ["ESPL.IO1", "BL.pin3"],
  TEMP: ["ESPL.IO2", "BL.pin4", "JT.pin2", "R6.pin1"],
  IO3: ["ESPL.IO3", "BL.pin5"],
  ENCA: ["ESPL.IO4", "BL.pin6", "JA.pin1"],
  ENCB: ["ESPL.IO5", "BL.pin7", "JB.pin1"],
  SPDIN: ["ESPL.IO6", "BL.pin8", "U1.pin2", "R1.pin1"],
  DIRIN: ["ESPL.IO7", "BL.pin9", "U1.pin5", "R2.pin1"],
  BRKIN: ["ESPR.IO8", "BR.pin9", "U1.pin9", "R3.pin1", "R5.pin1"],
  SPDOUT: ["U1.pin3", "R4.pin1", "JRIO.pin4", "JRIOB.pin4"],
  DIROUT: ["U1.pin6", "JRIO.pin5", "JRIOB.pin5"],
  BRKOUT: ["U1.pin8", "JRIO.pin6", "JRIOB.pin6"],
  CANTX: ["ESPR.IO9", "BR.pin8", "JCAN.pin3"],
  CANRX: ["ESPR.IO10", "BR.pin7", "JCAN.pin4"],
  SDA: ["ESPR.IO11", "BR.pin6", "JX.pin4"],
  SCL: ["ESPR.IO12", "BR.pin5", "JX.pin3"],
  SERVO: ["ESPR.IO13", "BR.pin4", "JS.pin1"],
}
const power = new Set(["GND", "V3", "V5RIO", "V5ESP", "V5EXT"])
const sel = (p: string) => { const [c, pin] = p.split("."); return `.${c} > .${pin}` }
const hdr = "_id1.0mm_od1.8mm"
const ax = "axial_p10.16mm_id0.9mm_od1.8mm"
const espRow = (side: number) => (
  <footprint>
    {Array.from({ length: 9 }, (_, i) => [
      <platedhole key={`h${i}`} portHints={[`pin${i + 1}`]} pcbX={0} pcbY={(4 - i) * 2.54} shape="circle" holeDiameter="1.0mm" outerDiameter="1.8mm" />,
      <smtpad key={`p${i}`} portHints={[`pin${i + 1}`]} pcbX={side * 1.45} pcbY={(4 - i) * 2.54} shape="rect" width="2.3mm" height="1.5mm" layer="top" />,
    ])}
  </footprint>
)
const T = (p: { t: string; x: number; y: number; s?: number }) => <silkscreentext text={p.t} pcbX={p.x} pcbY={p.y} fontSize={`${p.s ?? 1.0}mm`} />

export default () => (
  <board width={`${W}mm`} height={`${H}mm`} placementDrcChecksDisabled minTraceWidth="0.4mm" minTraceClearance="0.25mm" minTraceToPadEdgeClearance="0.25mm" minViaHoleDiameter="0.4mm" minViaPadDiameter="0.8mm" minViaEdgeToPadEdgeClearance="0.3mm">
    {/* ESP32-S3 SuperMini, USB end at the top edge, rows 15.24 apart; breakout rows outboard */}
    {/* ESP32-S3 SuperMini (18.02 x 23.95): hybrid pads = through hole (pins or sockets) + pad reaching 1.2 mm past the module edge (castellated, laid flat) */}
    <chip name="ESPL" pinLabels={espL} pcbX={-7.62} pcbY={19.5} footprint={espRow(-1)} />
    <chip name="ESPR" pinLabels={espR} pcbX={7.62} pcbY={19.5} footprint={espRow(1)} />
    <chip name="BL" footprint={`pinrow9_p2.54mm${hdr}`} pcbX={-11.8} pcbY={19.5} pcbRotation={-90} />
    <chip name="BR" footprint={`pinrow9_p2.54mm${hdr}`} pcbX={11.8} pcbY={19.5} pcbRotation={-90} />
    {/* nothing on the top layer under the module (its underside has bare pads); nothing on either layer under the antenna end */}
    <keepout shape="rect" pcbX={0} pcbY={18.86} width="12.6mm" height="23.6mm" layers={["top"]} />
    <keepout shape="rect" pcbX={0} pcbY={8.56} width="12.6mm" height="4.2mm" layers={["top", "bottom"]} />
    {/* v1E: keep-out strip 0.25 mm wide along from every board edge (v1D had one bottom track 0.16 mm from the top edge) */}
    <keepout shape="rect" pcbX={0} pcbY={H / 2 - 0.125} width={`${W}mm`} height="0.25mm" layers={["top", "bottom"]} />
    <keepout shape="rect" pcbX={0} pcbY={-H / 2 + 0.125} width={`${W}mm`} height="0.25mm" layers={["top", "bottom"]} />
    <keepout shape="rect" pcbX={-W / 2 + 0.125} pcbY={0} width="0.25mm" height={`${H}mm`} layers={["top", "bottom"]} />
    <keepout shape="rect" pcbX={W / 2 - 0.125} pcbY={0} width="0.25mm" height={`${H}mm`} layers={["top", "bottom"]} />
    <chip name="U1" footprint="dip14_w7.62mm_id0.9mm_od1.7mm" pcbX={0} pcbY={-3} />
    <capacitor name="C1" capacitance="100nF" footprint="axial_p5.08mm_id0.9mm_od1.8mm" pcbX={8.5} pcbY={1.5} pcbRotation={-90} />
    <diode name="D1" footprint="axial_p10.16mm_id1.1mm_od2.2mm" pcbX={-15.5} pcbY={15} pcbRotation={90} />
    <diode name="D2" footprint="axial_p10.16mm_id1.1mm_od2.2mm" pcbX={15.6} pcbY={15} pcbRotation={90} />
    <resistor name="R1" resistance="10k" footprint={ax} pcbX={-11.5} pcbY={-1} />
    <resistor name="R2" resistance="10k" footprint={ax} pcbX={-11.5} pcbY={-5} />
    <resistor name="R4" resistance="10k" footprint={ax} pcbX={-11.5} pcbY={-9} />
    <resistor name="R6" resistance="4.7k" footprint={ax} pcbX={-11.5} pcbY={-13} />
    <resistor name="R3" resistance="10k" footprint={ax} pcbX={11.5} pcbY={-9} />
    <resistor name="R5" resistance="10k" footprint={ax} pcbX={11.5} pcbY={-13} />
    <chip name="LK1" footprint={`pinrow2_p2.54mm${hdr}`} pcbX={-14.5} pcbY={3.6} />
    <chip name="JRIO" footprint="pinrow6_p3.81mm_id1.4mm_od2.4mm" pcbX={0} pcbY={-23.5} />
    <chip name="JRIOB" footprint={`pinrow6_p2.54mm${hdr}`} pcbX={0} pcbY={-17.2} />
    <chip name="JA" footprint={`pinrow3_p2.5mm${hdr}`} pcbX={-19.85} pcbY={18.5} pcbRotation={-90} />
    <chip name="JB" footprint={`pinrow3_p2.5mm${hdr}`} pcbX={-19.85} pcbY={9.5} pcbRotation={-90} />
    <chip name="JT" footprint={`pinrow3_p2.54mm${hdr}`} pcbX={-19.9} pcbY={-3} pcbRotation={-90} />
    <chip name="JP" footprint={`pinrow2_p2.54mm${hdr}`} pcbX={19.9} pcbY={20} pcbRotation={-90} />
    <chip name="JCAN" footprint={`pinrow4_p2.54mm${hdr}`} pcbX={19.9} pcbY={10} pcbRotation={-90} />
    <chip name="JX" footprint={`pinrow4_p2.54mm${hdr}`} pcbX={19.9} pcbY={-3} pcbRotation={-90} />
    <chip name="JS" footprint={`pinrow3_p2.54mm${hdr}`} pcbX={19.9} pcbY={-13.5} pcbRotation={-90} />
    <platedhole shape="circle" holeDiameter="3.6mm" outerDiameter="5.4mm" pcbX={-18.25} pcbY={28.4} />
    <platedhole shape="circle" holeDiameter="3.6mm" outerDiameter="5.4mm" pcbX={18.25} pcbY={28.4} />
    <platedhole shape="circle" holeDiameter="3.6mm" outerDiameter="5.4mm" pcbX={-18.25} pcbY={-28.4} />
    <platedhole shape="circle" holeDiameter="3.6mm" outerDiameter="5.4mm" pcbX={18.25} pcbY={-28.4} />
    {Object.entries(nets).flatMap(([net, pins]) =>
      pins.map((p, i) => (
        <trace key={`${net}${i}`} name={`${net}_${i}`} from={sel(p)} to={`net.${net}`} thickness={net === "V5EXT" ? "1.0mm" : power.has(net) ? "0.6mm" : "0.4mm"} />
      )))}
    <T t="WDL NODE v1E" x={0} y={-30.2} s={1.3} />
    <T t="5V G G SPD DIR BRK" x={0} y={-27.4} s={1.0} />
    <T t="USB" x={-15} y={30.6} s={0.9} />
    <T t="A S+G" x={-18.6} y={22.4} s={0.8} /><T t="B S+G" x={-18.6} y={13.4} s={0.8} /><T t="TEMP" x={-19.3} y={1.1} s={0.9} />
    <T t="5V IN" x={19.2} y={23.1} s={0.9} /><T t="CAN" x={19.6} y={15.4} s={0.9} /><T t="I2C" x={19.9} y={2.4} s={0.9} /><T t="SERVO" x={18.6} y={-17.6} s={0.8} />
    <T t="LK1" x={-14.5} y={5.6} s={0.8} />
    <T t="R3" x={11.5} y={-7.6} s={0.8} /><T t="R5" x={11.5} y={-11.6} s={0.8} /><T t="BRK: R3 OFF / R5 ON" x={12.5} y={-19.6} s={0.8} />
  </board>
)
