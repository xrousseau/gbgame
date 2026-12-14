// Decode the static playfield from a 64 KiB VICE RAM snapshot taken
// during Round 1 of the supplied C64 tape. No sprites or raster HUD.
const fs = require('node:fs');
const {deflateSync,crc32} = require('node:zlib');
const mem = fs.readFileSync(process.argv[2]);
const ptr = address => mem.readUInt16LE(address);
const round = Number(process.argv[4] || 1);
if (!Number.isInteger(round) || round < 1 || round > 12) throw Error('Round must be 1 to 12');
const table = ptr(0xa1ad+2*(round-1));
const rows = [];
const palette = [[98,170,98],[90,76,0],[131,117,238],[0,0,0],[49,48,156]];
if (mem.length !== 65536 || mem[ptr(0xa1ad)] !== 0x88) throw Error('Expected Round 1 RAM');
for(let i=1; i<=(mem[table]&127); i++) {
    const section = ptr(0xa242+mem[table+i]*2);
    // Stored top to bottom, consumed from the bottom by the scroller.
    for(let j=mem[section]; j>0; j-=10) {
        for(let y=31;y>=0;y--) {
            const scan = Buffer.alloc(321);
            for(let x=0;x<320;x++) {
                const block = mem[section+j+(x>>5)];
                const tile = mem[0x7000+block*16+(y>>3)*4+((x>>3)&3)];
                const bits = mem[0x4000+tile*8+(y&7)];
                const color = (bits>>(6-(x&6)))&3;
                scan[1+x] = color===3 && mem[0x2900+tile]===14 ? 4 : color;
            }
            rows.push(scan);
        }
    }
    console.log(i,mem[table+i],rows.length);
}
function u32(value) {
    const b = Buffer.alloc(4);
    b.writeUInt32BE(value);
    return b;
}
function chunk(tag,data) {
    const body=Buffer.concat([Buffer.from(tag),data]);
    return Buffer.concat([u32(data.length),body,u32(crc32(body))]);
}
fs.writeFileSync(process.argv[3],Buffer.concat([
    Buffer.from('89504e470d0a1a0a','hex'),
    chunk('IHDR',Buffer.concat([u32(320),u32(rows.length),Buffer.from([8,3,0,0,0])])),
    chunk('PLTE',Buffer.from(palette.flat())),
    chunk('IDAT',deflateSync(Buffer.concat(rows.reverse()))),
    chunk('IEND',Buffer.alloc(0))
]));
