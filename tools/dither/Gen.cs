// Dither table generator for UniEGA/UniCGA: see make-dither.ps1.
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices; using System.Collections.Generic; using System.Linq; using System.Threading.Tasks;
public static class Gen {
 public static int[] Load(string f,out int w,out int h){ using(var b=new Bitmap(f)){ w=b.Width;h=b.Height; var d=b.LockBits(new Rectangle(0,0,w,h),ImageLockMode.ReadOnly,PixelFormat.Format32bppRgb); var a=new int[w*h]; Marshal.Copy(d.Scan0,a,0,a.Length); b.UnlockBits(d); return a; } }
 public static void Save(string f,int[] a,int w,int h){ using(var b=new Bitmap(w,h,PixelFormat.Format32bppRgb)){ var d=b.LockBits(new Rectangle(0,0,w,h),ImageLockMode.WriteOnly,PixelFormat.Format32bppRgb); Marshal.Copy(a,0,d.Scan0,a.Length); b.UnlockBits(d); b.Save(f,ImageFormat.Png);} }
 public static void Put(int[] dst,int dw,int x,int y,int[] s,int sw,int sx,int sy,int w,int h){ for(int j=0;j<h;j++) for(int i=0;i<w;i++) dst[(y+j)*dw+x+i]=s[(sy+j)*sw+sx+i]&0xFFFFFF; }
 static readonly int[] M4={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
 static double L1(int v){ double c=v/255.0; return c<=0.04045?c/12.92:Math.Pow((c+0.055)/1.055,2.4); }
 static double[] Lin(int c){ return new[]{L1((c>>16)&255),L1((c>>8)&255),L1(c&255)}; }
 static double[] Lab(double r,double g,double b){ double l=Math.Pow(.4122214708*r+.5363325363*g+.0514459929*b,1/3.0),m=Math.Pow(.2119034982*r+.6806995451*g+.1073969566*b,1/3.0),s=Math.Pow(.0883024619*r+.2817188376*g+.6299787005*b,1/3.0);
  return new[]{.2104542553*l+.7936177850*m-.0040720468*s,1.9779984951*l-2.4285922050*m+.4505937099*s,.0259040371*l+.7827717662*m-.8086757660*s}; }
 static double[] LabC(int c){ var x=Lin(c); return Lab(x[0],x[1],x[2]); }
 public class Mix { public byte[] pat; public double L,A,B,pen; }
 // all candidate mixes of a palette; pen = contrast within the pattern
 static Mix Make(int[] cnt,double[][] lin,double[][] lab,double kL,double kC){ int n=cnt.Sum(); double r=0,g=0,b=0; for(int i=0;i<16;i++) if(cnt[i]>0){ r+=lin[i][0]*cnt[i]/n;g+=lin[i][1]*cnt[i]/n;b+=lin[i][2]*cnt[i]/n; }
  var q=Lab(r,g,b); double p=0; for(int i=0;i<16;i++) if(cnt[i]>0){ double dl=lab[i][0]-q[0],da=lab[i][1]-q[1],db=lab[i][2]-q[2]; p+=cnt[i]*(kL*dl*dl+kC*(da*da+db*db))/n; }
  var m=new Mix{L=q[0],A=q[1],B=q[2],pen=p}; var ord=Enumerable.Range(0,16).OrderBy(i=>lab[i][0]).ToArray(); m.pat=new byte[16]; int z=0; foreach(var i in ord) for(int c=0;c<cnt[i]*16/n;c++) m.pat[z++]=(byte)i; return m; }
 public static List<Mix> Mixes(int[] pal,bool full,double kL,double kC){ var lin=pal.Select(Lin).ToArray(); var lab=pal.Select(LabC).ToArray(); var o=new List<Mix>(); var c=new int[16];
  for(int i=0;i<16;i++){ c[i]=16;o.Add(Make(c,lin,lab,kL,kC));c[i]=0; for(int j=i+1;j<16;j++){ for(int k=1;k<16;k+=full?1:3){ c[i]=k;c[j]=16-k;o.Add(Make(c,lin,lab,kL,kC)); } c[i]=c[j]=0;
   for(int m=j+1;m<16;m++){ if(full) for(int x=1;x<7;x++) for(int y=1;y<8-x;y++){ c[i]=x;c[j]=y;c[m]=8-x-y;o.Add(Make(c,lin,lab,kL,kC)); } else for(int x=0;x<3;x++){ c[i]=c[j]=c[m]=1; c[x==0?i:x==1?j:m]=2; o.Add(Make(c,lin,lab,kL,kC)); }
    c[i]=c[j]=c[m]=0; if(full) for(int n=m+1;n<16;n++){ c[i]=c[j]=c[m]=c[n]=1;o.Add(Make(c,lin,lab,kL,kC)); c[i]=c[j]=c[m]=c[n]=0; } } } } return o; }
 static double kH=2.2; // hue/chroma weight against lightness
 static int Best(double[] t,double[][] arr,int n,out double e){ double b=1e30;int bi=0; double[] L=arr[0],A=arr[1],B=arr[2],P=arr[3]; for(int i=0;i<n;i++){ double d=P[i]; if(d>=b) continue; double x=t[0]-L[i]; d+=x*x; x=t[1]-A[i]; d+=kH*x*x; x=t[2]-B[i]; d+=kH*x*x; if(d<b){b=d;bi=i;} } e=b; return bi; }
 static double[][] Arr(List<Mix> m){ return new[]{m.Select(x=>x.L).ToArray(),m.Select(x=>x.A).ToArray(),m.Select(x=>x.B).ToArray(),m.Select(x=>x.pen).ToArray()}; }
 public static byte[][] Table(int[] pal,double kL,double kC){ var m=Mixes(pal,true,kL,kC); var a=Arr(m); var o=new byte[32768][]; Parallel.For(0,32768,i=>{ int r=(i>>10)&31,g=(i>>5)&31,b=i&31; double e; o[i]=m[Best(LabC(((r<<3|r>>2)<<16)|((g<<3|g>>2)<<8)|(b<<3|b>>2)),a,m.Count,out e)].pat; }); return o; }
 public static int[] Render(int[] a,int w,int[] pal,byte[][] t){ var o=new int[a.Length]; for(int i=0;i<a.Length;i++){ int c=a[i]; o[i]=pal[t[((c>>9)&0x7C00)|((c>>6)&0x3E0)|((c>>3)&31)][M4[((i/w)&3)*4+((i%w)&3)]]]; } return o; }
 public static int[] Opt(int[][] imgs,int[] start,double kL,double kC,double uni,int secs){ var hist=new Dictionary<int,double>(); foreach(var a in imgs) foreach(var x in a){ int c=(x&0xE0E0E0)|((x>>3)&0x1C1C1C)|((x>>6)&0x030303); double v; hist.TryGetValue(c,out v); hist[c]=v+1.0/a.Length; }
  var tg=hist.OrderByDescending(x=>x.Value).Take(110).Select(x=>Tuple.Create(LabC(x.Key),Math.Sqrt(x.Value))).ToList(); int[] lv={0,85,170,255}; var all=new List<int>(); foreach(var r in lv)foreach(var g in lv)foreach(var b in lv){ all.Add(r<<16|g<<8|b); tg.Add(Tuple.Create(LabC(r<<16|g<<8|b),uni)); }
  Func<int[],double> cost=p=>{ var m=Mixes(p,false,kL,kC); var a=Arr(m); double s=0,e; foreach(var t in tg){ Best(t.Item1,a,m.Count,out e); s+=e*t.Item2; } return s; };
  var pal=(int[])start.Clone(); double cur=cost(pal); var sw=System.Diagnostics.Stopwatch.StartNew(); bool ch=true; while(ch&&sw.Elapsed.TotalSeconds<secs){ ch=false; for(int s=4;s<16&&sw.Elapsed.TotalSeconds<secs;s++){ var cand=all.Where(c=>!pal.Contains(c)).ToArray(); var res=new double[cand.Length]; Parallel.For(0,cand.Length,i=>{ var p=(int[])pal.Clone(); p[s]=cand[i]; res[i]=cost(p); }); int bi=Array.IndexOf(res,res.Min()); if(res[bi]<cur-1e-9){cur=res[bi];pal[s]=cand[bi];ch=true;} } } Console.WriteLine("cost {0:F5} {1:F0}s",cur,sw.Elapsed.TotalSeconds); return pal; }
 static readonly int[] C4={0,12,8,4,10,6,2,14,1,13,9,5,11,7,3,15}; static readonly int[] C2={0,2,3,1};
 public static int[] Cga(int[] a,int w,double lo,double hi,double top,double gam){ int h=a.Length/w; var o=new int[a.Length*2]; for(int y=0;y<h;y++) for(int x=0;x<w;x++){ int c=a[y*w+x]; double l=(.299*((c>>16)&255)+.587*((c>>8)&255)+.114*(c&255)); double v= l<lo?0: l>=hi?64: Math.Pow((l-lo)/(hi-lo),gam)*top*64; int t=C4[(y&3)*4+(x&3)]*4+C2[((y>>2)&1)*2+((x>>2)&1)]; int p=t<Math.Round(v)?0xFFFFFF:0; o[2*y*w+x]=p;o[(2*y+1)*w+x]=p; } return o; }
 public static int NumPatterns;
 // Patterns, two pixels per byte, two bytes per row, matrix already applied; and the index of each 5:5:5 colour's.
 public static string Header(byte[][] t){ var ids=new Dictionary<string,int>(); var pats=new List<byte[]>(); var idx=new int[32768];
  for(int i=0;i<32768;i++){ var p=new byte[8]; for(int y=0;y<4;y++) for(int x=0;x<4;x++) p[y*2+x/2]|=(byte)(t[i][M4[y*4+x]]<<((x&1)==0?4:0)); string k=BitConverter.ToString(p); int id; if(!ids.TryGetValue(k,out id)){ id=pats.Count; ids[k]=id; pats.Add(p); } idx[i]=id; }
  NumPatterns=pats.Count; var s=new System.Text.StringBuilder(); s.Append("static const BYTE gajHiPat["+pats.Count+"][8] = {\r\n");
  foreach(var p in pats) s.Append("    { "+string.Join(", ",p.Select(b=>"0x"+b.ToString("X2")))+" },\r\n"); s.Append("};\r\nstatic const USHORT gausHiIndex[32768] = {\r\n");
  for(int i=0;i<32768;i+=16) s.Append("    "+string.Join(", ",idx.Skip(i).Take(16))+",\r\n"); s.Append("};\r\n"); return s.ToString(); }
}