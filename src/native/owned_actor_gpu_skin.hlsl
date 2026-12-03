// Our characters' skinning: the same double operations and addition order as cpu_deform.cpp / the observed x87-53
// paths. Compiled by the build with the Windows SDK's fxc (src/d3d8/CMakeLists.txt) and embedded in owned_actor_gpu_skin.cpp.
ByteAddressBuffer sourceData:register(t0);
ByteAddressBuffer palette:register(t1);
struct Work { uint source,a,b,kind,position,normal; };
StructuredBuffer<Work> work:register(t2);
RWByteAddressBuffer outputData:register(u0);
cbuffer C:register(b0){uint count;};
double load1(uint at){return (double)asfloat(sourceData.Load(at));}
double3 load3(uint at){return (double3)asfloat(palette.Load3(at));}
[numthreads(64,1,1)]void main(uint3 id:SV_DispatchThreadID){
 if(id.x>=count)return;
 Work w=work[id.x];uint s=w.source,a=w.a,b=w.b,kind=w.kind;
 precise double3 p,n;
 if(kind==0){
  p=((load1(s+8)*load3(a+32)+load1(s+4)*load3(a+16))+load1(s)*load3(a))+load3(a+48);
  n=(load1(s+20)*load3(a+32)+load1(s+16)*load3(a+16))+load1(s+12)*load3(a);
 }else{
  precise double3 x0=load1(s)*load3(a),y0=load1(s+8)*load3(a+16),z0=load1(s+16)*load3(a+32),t0=load1(s+24)*load3(a+48);
  precise double3 x1=load1(s+4)*load3(b),y1=load1(s+12)*load3(b+16),z1=load1(s+20)*load3(b+32),t1=load1(s+28)*load3(b+48);
  if(kind==1)p=(((t0+z0)+y0)+x0)+(((t1+y1)+x1)+z1);
  else if(kind==2)p=(((x0+y0)+t0)+z0)+(((x1+y1)+t1)+z1);
  else if(kind==3)p=(((x0+t0)+z0)+y0)+(((x1+t1)+z1)+y1);
  else p=(((y0+x0)+t0)+z0)+(((y1+x1)+t1)+z1);
  x0=load1(s+32)*load3(a);y0=load1(s+40)*load3(a+16);z0=load1(s+48)*load3(a+32);
  x1=load1(s+36)*load3(b);y1=load1(s+44)*load3(b+16);z1=load1(s+52)*load3(b+32);
  if(kind==1)n=((z0+y0)+x0)+((z1+y1)+x1);
  else if(kind==2)n=((x0+z0)+y0)+((x1+z1)+y1);
  else if(kind==3)n=((z0+y0)+x0)+((x1+z1)+y1);
  else n=((x0+z0)+y0)+((z1+y1)+x1);
 }
 outputData.Store3(w.position,asuint((float3)p));
 outputData.Store3(w.normal,asuint((float3)n));
}
