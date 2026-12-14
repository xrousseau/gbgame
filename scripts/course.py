"""Compile the C64 round layouts and shared centre lines into sorted Game Boy road strips."""
from pathlib import Path
from itertools import groupby

# One node every four C64 character rows. X in GB tiles, bottom to top.
# Adjacent repeated coordinates indicate a fork or merge.
parts = [
 [(5,13),(3,11),(5,9,13),(7,7,15),(5,9,17),(3,11,15),(5,13)],
 [(5,13),(7,11,15),(9,9,17),(7,11,15),(5,13,13),(3,11,15),(5,9,17),
  (7,7,15),(5,9,13),(3,11,11),(5,9,13),(7,7,15),(5,9,17),(3,11,15),(5,13)],
 [(5,13),(7,15),(9,17),(7,15)] * 3 + [(5,13)],
 [(5,13),(7,15),(9,17),(7,15),(6,13),(6,11,15),(5,10,17),(3,10,19),
  (5,9,17),(7,7,16),(5,16),(1,15),(3,13,17),(5,9,19),(7,7,17),(5,9,13)],
 [(5,9,13),(4,11,11),(4,9,13),(3,8,15),(1,8,17),(3,7,16),(5,5,16),
  (3,15),(1,13),(3,11),(5,13),(7,15),(11,19),(9,17),(7,15),(5,13)],
 # Twin ridge and the broken left spur. The spur rejoins across a gap.
 [(5,13),(7,15),(9,17),(11,19),(10.5,18.5),(10,18),(9.5,17.5),(9,17),
  (7,15),(5,13),(7,11),(9,9),(7,11),(5,13),(3,7,17)],
 [(3,7,17),(1,9,19),(3,13,17),(5,15,15),(9,13),(7,12.5),(9,12),
  (11,11.5),(11,11),(9,9),(7,11),(3,15),(1,17),(3,15),(5,13)],
 # Four-way switchbacks and a three-lane climb.
 [(5,13),(7,15),(9,17),(7,15),(5,13),(3,11,15),(1,5,9,17),(3,7,11,19),
  (5,9,13,17),(3,7,15,15),(1,9,13,17),(3,11,15,19),(1,9,17,17),(3,7,15),(5,9,17)],
 [(5,9,17),(3,7,19),(2.5,6.5,18.5),(2,6,18),(1.5,5.5,17.5),(1,5,17),
  (3,7,15),(5,9,13),(7,11,11),(9,13),(5,15),(1,17),(3,13),(5,9),(7,11),(5,13)],
 # Causeways and the broken bridge.
 [(5,13),(7,15),(9,17),(7,19),(5,9,17),(3,11,15),(5,13,17),(7,11,19),
  (6.5,10.5,18.5),(6,10,18),(5.5,9.5,17.5),(5,9,17),(7,11,15),
  (9,13,13),(11,11,15),(9,13,17)],
 [(9,13,17),(7,15,19),(5,17,17),(3,15),(5,13),(7,15),(9,17),(7,19),
  (5,18.5),(3,18),(1,17.5),(3,17),(5,15),(3,7,11),(1,9,9),(3,7,11),(5,13)]
]

# Section IDs from the twelve pointer lists at $a1ad in the supplied tape.
orders = [
 [0,1,2,0,3,4,3,4], [2,5,6,2,0,1,3,4,0,1], [0,5,6,3,4,2,7,8],
 [0,9,10,5,6,7,8,1], [0,7,8,5,6,9,10], [3,4,9,10,7,8],
 [7,8,3,4,5,6,9,10], [4,9,10,7,8,5,6,3], [7,8,9,10,0,1,2,5,6,0],
 [6,3,4,0,1,2,7,8,5], [9,10,9,10,1,2,3,4], [0,7,8,3,4,9,10,1,2,3,4]
]

# Landmark columns, keyed by section type and node. Trees are two tiles
# wide. One pond fits between the lanes at the indicated column.
trees = {
    (0,0):[16,18], (0,1):[14,16], (0,2):[18],
    (1,7):[18], (1,8):[16,18], (1,9):[14,16,18], (1,10):[18],
    (2,0):[2], (2,1):[0,4], (2,2):[0,2], (2,3):[0], (2,11):[18],
    (3,0):[2], (3,1):[0], (4,11):[0], (4,12):[0,2], (4,13):[0],
    (5,1):[0], (5,2):[2], (5,3):[0,2,4], (5,4):[2], (5,6):[0,2], (5,7):[0],
    (6,2):[0], (6,3):[0,2], (6,5):[4], (6,7):[0,2], (6,8):[0],
    (6,11):[10,12], (6,12):[6,12], (7,1):[0,2], (7,2):[0],
    (8,0):[10,12], (8,1):[12], (8,12):[16], (8,13):[14,16,18], (8,14):[16,18],
    (9,1):[2], (9,2):[0], (10,13):[16], (10,14):[14,16], (10,15):[18]
}
ponds = {(1,4):7, (2,2):11, (2,3):9, (2,9):11, (5,1):11, (9,0):9, (9,1):11}

def strips(a,b):
    if len(a) == len(b):
        return list(zip(a,b))
    if len(a) > len(b):
        return [(x,min(b,key=lambda y:abs(y-x))) for x in a]
    return [(min(a,key=lambda x:abs(y-x)),y) for y in b]

def course_rows():
    rows = []
    for order in orders:
        for i,part in enumerate(order):
            assert set(parts[order[i-1]][-1]) == set(parts[part][0])
    offsets = []
    for part,nodes in enumerate(parts):
        offsets.append(len(rows))
        for j,(a,b) in enumerate(zip(nodes,nodes[1:])):
            a,b = [tuple(sorted(set(n))) for n in (a,b)]
            edges = strips(a,b)
            if (part,j) == (9,13):
                edges = [(9,11),(13,11),(13,15)]
            # A junction can share one centre between two exits.
            length = int(max(2,max(abs(y-x) for x,y in edges)))
            slope = 0
            if part == 3 and 3 <= j <= 10 or part == 4 and j <= 6:
                slope = 1
            if length > 2 or part == 4 and 7 <= j <= 11:
                slope = -1
            if (part==5 and 3<=j<7 or part==6 and 4<=j<8 or
                part==8 and 1<=j<5 or part==9 and 7<=j<11 or part==10 and 7<=j<11):
                slope = 1
            if (part==7 and j in (2,3,4,5,6,7)) or (part==9 and 2<=j<7):
                slope = -1
            for k in range(length):
                # Endpoints in four-pixel units keep the gentle bends smooth.
                lanes = []
                for x,y in edges:
                    start = 2*x+k*(y-x)*2//length
                    end = 2*x+(k+1)*(y-x)*2//length
                    lanes.append((int(end),int(end-start)))
                decor = {}
                if k < 2:
                    for col in trees.get((part,j),[]):
                        decor[col] = 166 + 2*(1-k)
                    if (part,j) in ponds:
                        decor[ponds[part,j]] = 170 + 2*(1-k)
                # Bit n removes just lane n. The invisible path still guides
                # jumping cars and lets traffic continue beyond the break.
                gap = 0
                if part == 6 and j == 3 and 1 <= k <= 2: gap = 1
                if part == 7 and j == 7: gap = 2
                if part == 9 and j == 13: gap = 7
                rows.append((lanes,slope,decor,gap))
    offsets.append(len(rows))
    for i,(lanes,_,_,gap) in enumerate(rows):
        assert 1 <= len(lanes) <= 4
        assert all(2 <= p <= 38 and -2 <= d <= 2 for p,d in lanes)
        assert {p for p,d in rows[i-1][0]} == {p-d for p,d in lanes}
    return rows,offsets


def landscape(rows,offsets):
    # Work bottom-up in world pixels. A raised edge casts its rock face
    # down the screen. Draw the roads last so junctions are always clear.
    ground = [bytearray([2]*160) for _ in range(len(rows)*8)]
    roads = []
    height = 0
    for i,(lanes,slope,_,gap) in enumerate(rows):
        if slope > 0:
            height = min(24,height+2)
        elif slope < 0 or height:
            height = max(0,height-2)
        for dy in range(8):
            y = i*8+dy
            centres = [p*4-(8-dy)*d//2 for p,d in lanes]
            roads.append(centres)
            if height:
                for cx in centres:
                    for x in range(cx-8,cx+8):
                        for depth in range(1,height+1):
                            ground[y-depth][x] = 3
    # Shade the exposed wall once, after overlapping projections unite.
    for y in reversed(range(len(ground))):
        line = ground[y]
        for x,ink in enumerate(line):
            if ink != 3 or ground[y-1][x] != 3:
                continue
            # Stagger the cracks in two courses of basalt.
            rx = (x + (3 if y & 4 else 0)) & 7
            if rx and not (y % 4 == 0 and rx < 5):
                line[x] = 1 if rx == 1 and y % 4 == 3 else 2
    for y,centres in enumerate(roads):
        slope = rows[y//8][1]
        for x in range(160):
            # Clip the shoreline to the diagonals instead of square tiles.
            i = y//8
            if offsets[9]+5 <= i < offsets[10]+24 and ground[y][x] == 2:
                ground[y][x] = 2 if (y%8 == 2 and x%8 < 3 or y%8 == 6 and x%8 >= 5) else 3
            distance = min(abs(2*x+1-2*cx) for cx in centres)
            if distance >= 16:
                continue
            if distance >= 13:
                ink = 3
            elif slope > 0:
                ink = 0 if distance < 11 else 1
            elif slope < 0 and distance >= 9:
                ink = 2
            elif slope < 0 and distance >= 7:
                ink = 0
            else:
                ink = 1
            ground[y][x] = ink
    return ground


def compile_course():
    rows,offsets = course_rows()
    pixels = landscape(rows,offsets)
    # T_GRASS is also used by the title screen. Reserve its index even
    # if the first course row changes. Skip the font and landmark tiles.
    tiles = {bytes([2]*64): 0}
    maps = []
    circuit = []
    for i,(lanes,slope,decor,gap) in enumerate(rows):
        line = []
        for col in range(20):
            tile = bytes(v for y in range(i*8+7,i*8-1,-1)
                         for v in pixels[y][col*8:col*8+8])
            n = tiles.setdefault(tile,len(tiles))
            line.append(n+2 if n<126 else n+48)
        # The coasts flank the causeways. Only paint open ground, so
        # slanted road edges and the rock faces keep their silhouettes.
        if offsets[5]+17 <= i < offsets[6]+17:
            shore = min(20,14+abs(i-offsets[6])//3)
            for x in range(shore,20):
                if line[x] == 2: line[x] = 1
        for n,(p,d) in enumerate(lanes):
            if gap & (1<<n):
                for x in range(min(p,p-d)//2-1,max(p,p-d)//2+1):
                    if all(gap & (1<<m) or abs(4*x+2-2*q+v)>=5
                           for m,(q,v) in enumerate(lanes)):
                        line[x] = 1
        for col,tile in decor.items():
            line[col:col+2] = [tile,tile+1]
        if line not in maps:
            maps.append(line)
        circuit.append((lanes,slope,maps.index(line),gap))
    print(len(rows),'rows,',len(maps),'unique strips,',len(tiles),'tiles')
    assert len(tiles)<=208 and len(rows)<65536
    out = ['// Generated by scripts/course.py. Do not edit.',
           '#define ROUND_COUNT %d' % len(orders),
           'static const uint8_t routes[ROUND_COUNT][12] = {']
    for route in orders:
        assert len(route)<12
        out.append('    {'+','.join(map(str,route+[255]))+'},')
    out += ['};','static const uint16_t boundaries[] = {'+','.join(map(str,offsets))+'};',
            'static const Strip circuit[] = {']
    # Font IDs 128..147 never appear in scenery. Use them to repeat
    # the preceding tile, and put the byte offset directly in the strip.
    packed_rows = []
    starts = []
    size = 0
    for line in maps:
        starts.append(size)
        encoded = []
        for tile,run in groupby(line):
            assert not 128 <= tile <= 147
            n = len(list(run))
            encoded.extend([tile]*n if n < 3 else [tile,128+n-1])
        packed_rows.append(encoded)
        size += len(encoded)
    print('Scenery:',size,'bytes, saved',20*len(maps)-size)
    for lanes,slope,art,gap in circuit:
        codes = [p*5+d+2 for p,d in lanes]
        out.append('    {{%3d,%3d,%3d,%3d},%2d,%d,%3d},' % (*(codes+[0]*4)[:4],slope,gap,starts[art]))
    out += ['};','static const uint8_t scenery[] = {']
    for line in packed_rows:
        out.append('    '+','.join(map(str,line))+',')
    out += ['};']
    data = ['// Generated by scripts/course.py. Tiles 128 through 173 are reserved.',
            '#define LAND_TILES %d' % len(tiles),
            'static const uint8_t land[] = {']
    for tile in tiles:
        packed = [sum(((tile[r*8+x]>>bit)&1)<<(7-x) for x in range(8))
                  for r in range(8) for bit in (0,1)]
        data.append('    '+','.join('0x%02x'%v for v in packed)+',')
    data += ['};']
    root = Path(__file__).resolve().parents[1]/'src'
    (root/'course.h').write_text('\n'.join(out)+'\n')
    (root/'land.h').write_text('\n'.join(data)+'\n')

if __name__ == '__main__':
    compile_course()
