#!/usr/bin/env node
// Writes the part drawings from workbench_mock.html (const Glyphs = {...}) into SSparkWorkbench.cpp,
// between the "generated: begin" and "generated: end" lines.   node Tools/Hud/glyphs_to_cpp.js
const fs = require('fs'), path = require('path');
const mock = fs.readFileSync(path.join(__dirname, 'workbench_mock.html'), 'utf8');
const cppPath = path.join(__dirname, '../../Source/Spark/Private/SSparkWorkbench.cpp');
const source = mock.match(/const Glyphs = (\{[\s\S]*?\n\});/);
if (!source) throw new Error('no Glyphs table in the mock');
const glyphs = eval('(' + source[1] + ')');
const f = v => { const s = String(+(v || 0).toFixed(3)); return (s.includes('.') ? s : s + '.0') + 'f'; };
const strokes = [], drawings = [];
for (const [id, ops] of Object.entries(glyphs)) {
  drawings.push(`\t\t{ "${id}", ${strokes.length}, ${ops.length} },`);
  for (const op of ops) strokes.push(`\t\t{ '${op[0]}', ${[1, 2, 3, 4, 5].map(i => f(op[i])).join(', ')} },`);
}
const text = `\tstatic const FStroke Strokes[] = {\n${strokes.join('\n')}\n\t};\n\tstatic const FDrawing Drawings[] = {\n${drawings.join('\n')}\n\t};\n`;
const cpp = fs.readFileSync(cppPath, 'utf8');
const out = cpp.replace(/(\t\/\/ --- generated: begin ---\n)[\s\S]*?(\t\/\/ --- generated: end ---)/, (m, a, b) => a + text + b);
if (out === cpp && !cpp.includes(text)) throw new Error('markers not found in ' + cppPath);
fs.writeFileSync(cppPath, out);
console.log(`${drawings.length} drawings, ${strokes.length} strokes`);
