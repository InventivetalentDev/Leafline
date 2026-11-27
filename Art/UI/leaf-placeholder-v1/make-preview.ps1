param([string]$Directory = $PSScriptRoot)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$probe = [System.Drawing.Bitmap]::new(1,1)
$probe.Dispose()
$references = [AppDomain]::CurrentDomain.GetAssemblies() | Where-Object { $_.GetName().Name -match 'Drawing|Gdi|Windows.Core' } | ForEach-Object { $_.Location }
Add-Type -ReferencedAssemblies $references -TypeDefinition @'
using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
public static class LeafAssetPreview {
    static string root;
    static void Label(Graphics g,string text,float x,float y,float size,Color color) {
        using(Font f=new Font("Segoe UI",size,FontStyle.Regular,GraphicsUnit.Pixel))
        using(Brush b=new SolidBrush(color)) g.DrawString(text,f,b,x,y);
    }
    static void Image(Graphics g,string name,float x,float y,float w,float h) {
        using(Bitmap b=new Bitmap(Path.Combine(root,name+".png"))) g.DrawImage(b,new RectangleF(x,y,w,h));
    }
    static void Slice(Graphics g,string name,float x,float y,float w,float h,int l,int t,int r,int b,Color tint,float fraction=1) {
        using(Bitmap im=new Bitmap(Path.Combine(root,name+".png")))
        using(ImageAttributes attributes=new ImageAttributes()) {
            ColorMatrix matrix=new ColorMatrix();
            matrix.Matrix00=tint.R/255f; matrix.Matrix11=tint.G/255f; matrix.Matrix22=tint.B/255f; matrix.Matrix33=tint.A/255f;
            attributes.SetColorMatrix(matrix);
            float left=l*.5f,right=r*.5f,top=t*.5f,bottom=b*.5f;
            if(left+right>w) { float k=w/(left+right);left*=k;right*=k; }
            if(top+bottom>h) { float k=h/(top+bottom);top*=k;bottom*=k; }
            float[] xs={x,x+left,x+w-right,x+w},ys={y,y+top,y+h-bottom,y+h};
            float[] us={0,l,im.Width-r,im.Width},vs={0,t,im.Height-b,im.Height};
            for(int j=0;j<3;j++) for(int i=0;i<3;i++) {
                float end=Math.Min(xs[i+1],x+w*fraction),dw=end-xs[i],dh=ys[j+1]-ys[j];
                if(dw<=0 || dh<=0) continue;
                float sw=(us[i+1]-us[i])*dw/(xs[i+1]-xs[i]);
                g.DrawImage(im,new Rectangle((int)xs[i],(int)ys[j],(int)Math.Ceiling(dw),(int)Math.Ceiling(dh)),
                    us[i],vs[j],sw,vs[j+1]-vs[j],GraphicsUnit.Pixel,attributes);
            }
        }
    }
    static void Meter(Graphics g,float x,float y,float width,float fraction) {
        Slice(g,"Bar_Track",x,y,width,16,12,12,12,12,Color.White);
        Slice(g,"Bar_Fill",x,y,width,16,12,12,12,12,Color.FromArgb(255,163,192,77),fraction);
    }
    public static void Create(string directory) {
        root=directory;
        using(Bitmap canvas=new Bitmap(1344,880,PixelFormat.Format32bppArgb))
        using(Graphics g=Graphics.FromImage(canvas)) {
            g.Clear(Color.FromArgb(30,40,32));
            g.SmoothingMode=SmoothingMode.AntiAlias;g.InterpolationMode=InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode=PixelOffsetMode.HighQuality;g.TextRenderingHint=System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
            Color cream=Color.FromArgb(240,239,229),cyan=Color.FromArgb(178,225,228);
            Label(g,"Leafline / placeholder asset preview",32,18,25,cream);
            Slice(g,"Panel_Card",32,80,500,740,80,80,80,80,Color.White);
            Label(g,"Paused",64,128,36,cyan);
            Slice(g,"Button_Selected",60,230,444,64,64,64,32,32,Color.White);
            Label(g,"Resume",113,243,28,cream);
            string[] menu={"Options","Controls","Quit to title"};
            for(int i=0;i<menu.Length;i++) {
                Slice(g,"Button_Idle",60,320+i*90,444,64,32,64,64,32,Color.FromArgb(130,255,255,255));
                Label(g,menu[i],113,333+i*90,28,cream);
            }
            Slice(g,"Panel_Group",584,80,700,200,40,40,40,40,Color.White);
            Label(g,"Day 3: the old giant",612,108,28,cyan);
            Image(g,"Icon_Ant",612,169,72,72);Image(g,"Icon_Ant",726,169,72,72);Image(g,"Icon_Ant",840,169,72,72);
            Image(g,"Icon_Leaf",1048,160,72,72);Label(g,"3.0 x1.6",1134,184,25,cream);
            Slice(g,"Panel_Group",584,324,320,180,40,40,40,40,Color.White);
            Label(g,"gust coming",612,352,25,cyan);Label(g,"sheltered",612,438,24,cream);
            Slice(g,"Panel_Tag",932,324,352,80,24,24,24,24,Color.White);
            Label(g,"[E] Hold to cut a piece",953,350,22,cream);
            Label(g,"Tintable ant and leaf icons",954,440,20,cream);
            Image(g,"Icon_Ant",957,476,44,44);Image(g,"Icon_Leaf",1029,476,44,44);
            Slice(g,"Panel_Group",584,548,700,136,40,40,40,40,Color.White);
            Label(g,"Trail 1",612,566,24,cyan);Label(g,"Home 3   Lost 0     5 pieces left",612,605,21,cream);
            Meter(g,612,647,644,.65f);
            Slice(g,"Panel_Group",584,724,700,96,40,40,40,40,Color.White);
            Label(g,"Stamina",612,738,22,cyan);Meter(g,612,783,644,.72f);
            Label(g,"Actual exported PNGs; sample labels are not baked into the textures.",32,840,17,cream);
            canvas.Save(Path.Combine(directory,"Preview.png"),ImageFormat.Png);
        }
    }
}
'@
[LeafAssetPreview]::Create((Resolve-Path -LiteralPath $Directory))
Write-Output (Join-Path $Directory 'Preview.png')
