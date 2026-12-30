// Scenery and the land reflected in water. range is the game's fog start, end and extended draw distance.
// Return surface visibility and the share of its hue to restore. depth is the game's original fog distance.
float2 scenery_fog(float3 range,float inv,float depth,float distance_from_eye,float above_eye,float mist) {
 float original=saturate((range.y-depth)/(range.y-range.x));
 if(range.z>range.y && original<.2) {
  float knee=range.y-.2*(range.y-range.x);
  original=.2*saturate((range.z-depth)/(range.z-knee));
 }
 if(inv<=0) return float2(original,0);

 const float d=distance_from_eye,end=min(500,range.z);
 const float q=max(0,(d-range.x)*inv);
 const float high=smoothstep(.35,1.12,above_eye*inv)*smoothstep(.9,1.9,q);
 const float floor_share=.04*(1-smoothstep(.5*end,range.z,d));
 const float keep=lerp(floor_share,1,exp(-.99*pow(q,1.42)))*(1-.9*high);
 const float weight=smoothstep(0,1,(range.z-range.y)*inv)*smoothstep(0,.15,(depth-range.x)*inv);
 // Only return to the old tail where it fades more. Blending up to it made distant hills reappear.
 // In mist or fog, retain more of the original veil and restore less colour.
 const float tail=smoothstep(.5*end,end,d);
 const float lift=(1-tail)*(1-.65*mist);
 const float visible=lerp(min(original,keep),keep,lift);
 return float2(lerp(original,visible,weight),.52*weight*lift*pow(4*keep*(1-keep),1.25));
}
// Preserve some of the surface's hue where it would otherwise turn grey. Its brightness and the area's
// own fog colour stay as they are. The second weight vanishes both in clear air and in full fog.
float3 fog_colour(float3 surface,float2 fog,float3 air) {
 float3 result=lerp(air,surface,saturate(fog.x));
 if(fog.y>0) {
  const float3 luma=float3(.2126,.7152,.0722);
  const float y=dot(surface,luma);
  result=saturate(result+(surface-y)*(fog.y*dot(result,luma)/(y+33./255)));
 }
 return result;
}
