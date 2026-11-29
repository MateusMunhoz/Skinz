"""Read-only diagnostics for the current CS2 test process (no game writes)."""
import ctypes as C
from ctypes import wintypes as W
import argparse, json, struct, time
p=argparse.ArgumentParser(); p.add_argument('pid',type=int); p.add_argument('client',type=int); args=p.parse_args()
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD]; k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)];k.ReadProcessMemory.restype=W.BOOL
k.CloseHandle.argtypes=[W.HANDLE]
h=k.OpenProcess(0x410,False,args.pid)
if not h:raise C.WinError(C.get_last_error())
def read(a,fmt):
 n=struct.calcsize(fmt); b=C.create_string_buffer(n); done=C.c_size_t()
 if not k.ReadProcessMemory(h,C.c_void_p(a),b,n,C.byref(done)) or done.value!=n:raise ValueError('Unreadable memory')
 return struct.unpack(fmt,b.raw)[0]
def string(a):
 if not a:return ''
 out=bytearray()
 for i in range(64):
  v=read(a+i,'B')
  if not v:break
  out.append(v)
 return out.decode('utf-8',errors='replace')
try:
 pawn=read(args.client+0x2557538,'Q'); system=read(args.client+0x270C680,'Q'); services=read(pawn+0x12F0,'Q')
 count=read(services+0x48,'i'); data=read(services+0x50,'Q'); active=read(services+0x60,'I')
 if count<0 or count>64:raise ValueError('Invalid weapon count')
 result=[]; weapons=[]
 for i in range(count):
  handle=read(data+4*i,'I'); index=handle&0x7fff
  chunk=read(system+0x10+(index>>9)*8,'Q'); identity=chunk+(index&0x1ff)*0x70
  if read(identity+0x10,'I')!=handle:continue
  weapon=read(identity,'Q'); weapons.append((handle,weapon)); item=weapon+0x12E0
  row={'active':handle==active,'class':string(read(identity+0x20,'Q')),'definition':read(item+0x1BA,'H'),
       'paint':read(weapon+0x18A8,'i'),'wear':read(weapon+0x18B0,'f'),'itemHigh':read(item+0x1D0,'I'),
       'initialized':read(item+0x1E8,'B'),'attributes':[]}
  node=read(weapon+0x330,'Q')
  if node:row['meshMask']=read(node+0x348,'Q')
  row['attachmentHandle']=read(weapon+0x18D8,'I')
  n=read(item+0x210,'i'); attrs=read(item+0x218,'Q')
  if 0<=n<=128 and attrs:
   for j in range(n):
    attr=attrs+j*0x48; definition=read(attr+0x30,'H')
    if definition in (6,7,8):row['attributes'].append({'id':definition,'value':read(attr+0x34,'f')})
  result.append(row)
 print(json.dumps(result,indent=2))
 node=read(pawn+0x330,'Q')
 seen=set(); children=[]
 def walk(node,depth):
  if not node or node in seen or len(seen)>=64 or depth>6:return
  seen.add(node)
  try:
   owner=read(node+0x30,'Q');ident=read(owner+0x10,'Q');cls=string(read(ident+0x20,'Q'))
   row={'class':cls,'meshMask':read(node+0x348,'Q'),'depth':depth,'owner':hex(owner)}
   if cls=='cs2_hudmodel_weapon':
    block=read(owner,'6144s'); row['references']=[]
    for handle,weapon in weapons:
     for fmt,value in [('I',handle),('Q',weapon)]:
      needle=struct.pack(fmt,value); pos=block.find(needle)
      if pos>=0:row['references'].append({'offset':hex(pos),'value':hex(value)})
    vt=read(owner+0x1268,'Q');row['itemAccessor']=hex(read(vt+0x18,'Q')-args.client)
   children.append(row)
   walk(read(node+0x40,'Q'),depth+1)
   walk(read(node+0x48,'Q'),depth)
  except ValueError:return
 walk(read(node+0x40,'Q') if node else 0,0)
 print('Pawn scene children:',json.dumps(children))
 start=time.perf_counter()
 for _ in range(1000):read(pawn,'Q')
 print('1000 RPM reads ms:',round((time.perf_counter()-start)*1000,2))
finally:k.CloseHandle(h)
