// The frame generation shaders of the user's own Lossless.dll, as D3D bytecode, to GLSL.
// SPDX-License-Identifier: GPL-3.0-or-later. node glsl.js <folder with *.dxbc>
const fs = require('fs'), path = require('path'), dx = require('./dxbc2glsl.js'), dir = process.argv[2];
for (const [name, id, formats] of JSON.parse(fs.readFileSync(path.join(__dirname, 'graph.json'))).shaders)
    fs.writeFileSync(path.join(dir, name + '.comp'), dx.translate(dx.asmOfDxbc(fs.readFileSync(path.join(dir, id + '.dxbc'))),
        { input: 'RCDATA_' + id + '.dxbc.asm', output: name + '.comp', uavFormat: formats }));
