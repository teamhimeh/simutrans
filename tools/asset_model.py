"""Geometry and OBJ/LOD writer shared by the starter pack and local pak importers."""
from pathlib import Path
import math
import random
from vehicle_doors import Door, sliding_faces


def model_class(directory, *, cab_glass=False):
    root = Path(directory)
    (root / 'lod').mkdir(parents=True, exist_ok=True)

    class Model(_Model):
        directory = root
        windshields = cab_glass

    return Model


def normal(a,b,c):
    u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
    n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]);l=math.sqrt(sum(x*x for x in n))
    return tuple(x/max(l,1e-9) for x in n)

class _Model:
    directory: Path
    windshields = False
    def __init__(self):
        self.faces = []
        self.doors = []
        self.detail = False

    def passenger_door(self, side, z, width, bottom, top, depth, single=False, *, interior=''):
        profile = depth if isinstance(depth, tuple) else ((bottom, depth), (top, depth))
        self.doors.append(Door(side, z, width, profile, single, interior))

    def transform_doors(self, source, scale, sign=1):
        self.doors = [door.transformed(scale, sign) for door in source.doors]
    def poly(self,points,rgb,mat='plain',normals=None):
        if len(points)<3:return
        n=normal(*points[:3])
        if sum(v*v for v in n)<.1:return
        color=tuple(int(rgb[i:i+2],16)/255 for i in (0,2,4))
        self.faces.append((points,color,mat,normals or [n]*len(points),self.detail))
    def box(self,x,y,z,sx,sy,sz,color,mat='plain'):
        a,b,c=x-sx/2,y-sy/2,z-sz/2;d,e,f=x+sx/2,y+sy/2,z+sz/2
        for p in [((a,e,c),(a,e,f),(d,e,f),(d,e,c)),((a,b,f),(a,b,c),(d,b,c),(d,b,f)),((a,b,c),(a,e,c),(d,e,c),(d,b,c)),((d,b,f),(d,e,f),(a,e,f),(a,b,f)),((a,b,f),(a,e,f),(a,e,c),(a,b,c)),((d,b,c),(d,e,c),(d,e,f),(d,b,f))]:self.poly(p,color,mat)
    def rod(self,a,b,r,color,mat='metal',n=8):
        axis=[b[i]-a[i] for i in range(3)];l=math.sqrt(sum(v*v for v in axis));axis=[v/l for v in axis]
        helper=(1,0,0) if abs(axis[0])<.85 else (0,1,0)
        u=normal((0,0,0),axis,helper);v=normal((0,0,0),axis,u)
        for i in range(n):
            ns=[tuple(u[k]*math.cos(t)+v[k]*math.sin(t) for k in range(3)) for t in (i*math.tau/n,(i+1)*math.tau/n)]
            p=[tuple(c[k]+r*d[k] for k in range(3)) for c,d in ((a,ns[0]),(a,ns[1]),(b,ns[1]),(b,ns[0]))]
            self.poly(p,color,mat,[ns[0],ns[1],ns[1],ns[0]])
            self.poly((a,p[1],p[0]),color,mat);self.poly((b,p[3],p[2]),color,mat)
    def ellipsoid(self,x,y,z,sx,sy,sz,color,mat='plain',n=12,rings=6,seed=0):
        rng=random.Random(seed)
        def point(i,j):
            theta=math.pi*j/rings;phi=math.tau*(i%n)/n
            d=(math.sin(theta)*math.cos(phi),math.cos(theta),math.sin(theta)*math.sin(phi))
            wobble=1+.09*math.sin(i*3.7+j*5.3+seed) if mat=='foliage' else 1
            p=(x+sx*.5*d[0]*wobble,y+sy*.5*d[1]*wobble,z+sz*.5*d[2]*wobble)
            norm=(d[0]/sx,d[1]/sy,d[2]/sz);l=math.sqrt(sum(q*q for q in norm));return p,tuple(q/l for q in norm)
        for j in range(rings):
            for i in range(n):
                ids=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
                if j==0:ids=ids[1:]
                if j==rings-1:ids=ids[:3]
                pairs=[point(*q) for q in ids]
                self.poly([p for p,norm in pairs],color,mat,[norm for p,norm in pairs])
    def lettering(self,text,x,y,z,h,color='E3DFCC'):
        # Original monoline letter outlines extruded as thin round metal strokes.
        glyphs={'A':[(0,0,.3,1),(.3,1,.6,0),(.15,.45,.45,.45)],
          'C':[(.6,1,0,1),(0,1,0,0),(0,0,.6,0)],
          'E':[(.6,1,0,1),(0,1,0,0),(0,0,.6,0),(0,.5,.45,.5)],
          'F':[(.6,1,0,1),(0,1,0,0),(0,.5,.45,.5)],
          'I':[(.3,1,.3,0)],'L':[(0,1,0,0),(0,0,.6,0)],
          'M':[(0,0,0,1),(0,1,.3,.45),(.3,.45,.6,1),(.6,1,.6,0)],
          'N':[(0,0,0,1),(0,1,.6,0),(.6,0,.6,1)],
          'O':[(0,0,0,1),(0,1,.6,1),(.6,1,.6,0),(.6,0,0,0)],
          'R':[(0,0,0,1),(0,1,.6,1),(.6,1,.6,.5),(.6,.5,0,.5),(.3,.5,.6,0)],
          'T':[(0,1,.6,1),(.3,1,.3,0)],'Y':[(0,1,.3,.5),(.6,1,.3,.5),(.3,.5,.3,0)]}
        self.detail=True
        x-=len(text)*h*.42
        for char in text:
            for a,b,c,d in glyphs.get(char,[]):
                self.rod((x+a*h,y+b*h,z),(x+c*h,y+d*h,z),h*.045,color,'paint',6)
            x+=h*.84
        self.detail=False
    def save(self,name):
        for lod in (False,True):
            out=['# Original Simutrans 3D architectural asset, CC0-1.0','mtllib materials.mtl']
            faces=[f for f in self.faces if (f[4]!=1 if lod else f[4]!=-1)]
            # Keep normal and position indices independent. Vertices shared
            # by adjacent faces are written only once, even across hard edges.
            vertices, normals = {}, {}
            elements = []
            last = None
            grouped = self.doors and not lod
            # Locomotives and cabs can carry directional lamps. The normal
            # excludes side windows, open doors and horizontal skylights.
            cab = self.windshields and not lod and any(
                f[2] in ('rail-head','rail-warm','rail-lamp') for f in faces)
            group = ''
            for pts,col,mat,norms,tag in (sliding_faces(faces, self.doors) if grouped else faces):
                if grouped and tag != group:
                    elements.append(('g '+tag).rstrip())
                    group = tag
                assert len(pts)==len(norms), name
                if cab and mat=='glass' and abs(norms[0][2])>.42:
                    mat='cab-windscreen'
                if mat != last:
                    elements.append('usemtl '+mat)
                    last = mat
                corners = []
                for p,n in zip(pts,norms):
                    vi=vertices.setdefault((*p,*col),len(vertices)+1)
                    ni=normals.setdefault(tuple(n),len(normals)+1)
                    corners.append(f'{vi}//{ni}')
                elements.append('f '+' '.join(corners))
            for prefix,data in (('v ',vertices),('vn ',normals)):
                out.extend(prefix+' '.join(f'{v:.6f}' for v in row) for row in data)
            out.extend(elements)
            ((self.directory/'lod' if lod else self.directory)/(name+'.obj')).write_text('\n'.join(out)+'\n')
