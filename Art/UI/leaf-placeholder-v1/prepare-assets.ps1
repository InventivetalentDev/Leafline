param(
    [Parameter(Mandatory=$true)][string]$Manifest,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$drawingProbe = [System.Drawing.Bitmap]::new(1,1)
$drawingProbe.Dispose()
$drawingReferences = [AppDomain]::CurrentDomain.GetAssemblies() | Where-Object { $_.GetName().Name -match 'Drawing|Gdi|Windows.Core' } | ForEach-Object { $_.Location }
Add-Type -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class LeafPlaceholderExport {
    public static void RestorePanelInterior(Bitmap bitmap, string name) {
        // Background removal can mistake the flat dark centre for a hole. Fill only enclosed alpha holes;
        // an exterior flood keeps the irregular silhouette, open bites and outside transparency intact.
        int w=bitmap.Width,h=bitmap.Height;
        Rectangle all=new Rectangle(0,0,w,h);
        BitmapData data=bitmap.LockBits(all,ImageLockMode.ReadWrite,PixelFormat.Format32bppArgb);
        int stride=data.Stride;
        byte[] pixels=new byte[stride*h]; Marshal.Copy(data.Scan0,pixels,0,pixels.Length);
        bool[] outside=new bool[w*h]; int[] queue=new int[w*h]; int head=0,tail=0;
        for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
            if(x!=0 && y!=0 && x!=w-1 && y!=h-1) continue;
            int p=y*w+x;
            if(pixels[y*stride+x*4+3]<128 && !outside[p]) { outside[p]=true; queue[tail++]=p; }
        }
        while(head<tail) {
            int p=queue[head++],x=p%w,y=p/w;
            for(int d=0;d<4;d++) {
                int nx=x+(d==0?-1:d==1?1:0),ny=y+(d==2?-1:d==3?1:0);
                if(nx<0||ny<0||nx>=w||ny>=h) continue;
                int q=ny*w+nx;
                if(outside[q]||pixels[ny*stride+nx*4+3]>=128) continue;
                outside[q]=true; queue[tail++]=q;
            }
        }
        for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
            int p=y*w+x,k=y*stride+x*4;
            int maximum=Math.Max(pixels[k],Math.Max(pixels[k+1],pixels[k+2]));
            if(!outside[p] && (maximum<105 || pixels[k+3]<128)) {
                bool selected=name=="Button_Selected";
                pixels[k]=(byte)(selected?81:25); pixels[k+1]=(byte)(selected?83:36);
                pixels[k+2]=(byte)(selected?42:22); pixels[k+3]=(byte)(name=="Button_Idle"?120:210);
            }
        }
        Marshal.Copy(pixels,0,data.Scan0,pixels.Length); bitmap.UnlockBits(data);
    }
    // Export preparation only: crop surplus transparent canvas, resize, preserve alpha, write plain 8-bit RGBA PNG.
    public static Rectangle MainBounds(Bitmap bitmap) {
        Rectangle all = new Rectangle(0, 0, bitmap.Width, bitmap.Height);
        BitmapData data = bitmap.LockBits(all, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        int stride = data.Stride, w = bitmap.Width, h = bitmap.Height;
        byte[] pixels = new byte[Math.Abs(stride) * h];
        Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
        bitmap.UnlockBits(data);
        bool[] seen = new bool[w * h];
        int[] queue = new int[w * h];
        int best = 0;
        bool[] main = new bool[w*h];
        Rectangle bounds = all;
        for (int start = 0; start < seen.Length; start++) {
            if (seen[start] || pixels[(start / w) * stride + (start % w) * 4 + 3] < 64) continue;
            int head = 0, tail = 1, xmin = w, xmax = 0, ymin = h, ymax = 0;
            queue[0] = start; seen[start] = true;
            while (head < tail) {
                int p = queue[head++], x = p % w, y = p / w;
                xmin = Math.Min(xmin, x); xmax = Math.Max(xmax, x);
                ymin = Math.Min(ymin, y); ymax = Math.Max(ymax, y);
                for (int d = 0; d < 4; d++) {
                    int nx = x + (d == 0 ? -1 : d == 1 ? 1 : 0);
                    int ny = y + (d == 2 ? -1 : d == 3 ? 1 : 0);
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    int q = ny * w + nx;
                    if (seen[q] || pixels[ny * stride + nx * 4 + 3] < 64) continue;
                    seen[q] = true; queue[tail++] = q;
                }
            }
            if (tail > best) {
                best = tail; bounds = Rectangle.FromLTRB(xmin, ymin, xmax + 1, ymax + 1);
                Array.Clear(main,0,main.Length);
                for(int q=0;q<tail;q++) main[queue[q]]=true;
            }
        }
        if (best == 0) throw new Exception("No visible asset in input PNG");
        // Keep antialias pixels adjoining the main silhouette; discard detached background-removal flecks.
        bool[] halo = new bool[w*h];
        for(int p=0;p<main.Length;p++) if(main[p]) {
            int x=p%w,y=p/w;
            for(int dy=-2;dy<=2;dy++) for(int dx=-2;dx<=2;dx++) {
                int nx=x+dx,ny=y+dy;
                if(nx>=0 && nx<w && ny>=0 && ny<h) halo[ny*w+nx]=true;
            }
        }
        for(int p=0;p<halo.Length;p++) if(!halo[p]) pixels[(p/w)*stride+(p%w)*4+3]=0;
        data=bitmap.LockBits(all,ImageLockMode.WriteOnly,PixelFormat.Format32bppArgb);
        Marshal.Copy(pixels,0,data.Scan0,pixels.Length); bitmap.UnlockBits(data);
        int pad = 3;
        return Rectangle.FromLTRB(Math.Max(0,bounds.Left-pad),Math.Max(0,bounds.Top-pad),Math.Min(w,bounds.Right+pad),Math.Min(h,bounds.Bottom+pad));
    }
    public static void Export(string input, string output, int width, int height, bool icon, bool panel, string name) {
        using (Bitmap source = new Bitmap(input))
        using (Bitmap target = new Bitmap(width, height, PixelFormat.Format32bppArgb))
        using (Graphics graphics = Graphics.FromImage(target))
        using (ImageAttributes attributes = new ImageAttributes()) {
            if(panel) RestorePanelInterior(source,name);
            Rectangle bounds = MainBounds(source);
            graphics.Clear(Color.Transparent);
            graphics.CompositingMode = CompositingMode.SourceCopy;
            graphics.CompositingQuality = CompositingQuality.HighQuality;
            graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
            graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
            attributes.SetWrapMode(WrapMode.TileFlipXY);
            Rectangle destination = new Rectangle(1,1,width-2,height-2);
            if (icon) {
                double scale = Math.Min((width-16.0)/bounds.Width,(height-16.0)/bounds.Height);
                int dw = (int)Math.Round(bounds.Width*scale), dh = (int)Math.Round(bounds.Height*scale);
                destination = new Rectangle((width-dw)/2,(height-dh)/2,dw,dh);
            }
            graphics.DrawImage(source,destination,bounds.X,bounds.Y,bounds.Width,bounds.Height,GraphicsUnit.Pixel,attributes);
            target.Save(output,ImageFormat.Png);
        }
    }
}
'@ -ReferencedAssemblies $drawingReferences
$manifestData = Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
foreach ($asset in $manifestData.assets) {
    $destination = Join-Path $OutputDirectory ($asset.name + '.png')
    $sourcePath = if ([IO.Path]::IsPathRooted($asset.source)) { $asset.source } else { Join-Path (Split-Path -Parent (Resolve-Path -LiteralPath $Manifest)) $asset.source }
    [LeafPlaceholderExport]::Export($sourcePath, $destination, $asset.width, $asset.height, ($asset.role -eq 'icon'), ($asset.role -eq 'panel'), $asset.name)
    $exported = [System.Drawing.Bitmap]::new($destination)
    try {
        if ($exported.Width -ne $asset.width -or $exported.Height -ne $asset.height) { throw "Wrong export size: $destination" }
        if ($exported.GetPixel(0,0).A -ne 0) { throw "Export needs transparent corner: $destination" }
        Write-Output "$($asset.name): $($exported.Width)x$($exported.Height), RGBA"
    } finally { $exported.Dispose() }
}
