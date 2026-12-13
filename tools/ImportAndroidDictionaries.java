// Converts trusted Sumire Android v1.7.182 dictionary assets into Desktop's native format.
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

public class ImportAndroidDictionaries {
    static ObjectInputStream read(Path p) throws IOException {
        InputStream in = Files.newInputStream(p);
        if (p.toString().endsWith(".zip")) {
            ZipInputStream zip = new ZipInputStream(in);
            if (zip.getNextEntry() == null) throw new IOException("Empty zip: " + p);
            in = zip;
        }
        ObjectInputStream obj = new ObjectInputStream(new BufferedInputStream(in));
        obj.setObjectInputFilter(ObjectInputFilter.Config.createFilter("maxarray=20000000;maxdepth=8;maxrefs=100;java.util.BitSet;[J;[I;[C;[S;!*"));
        return obj;
    }
    static DataOutputStream out(Path p) throws IOException { return new DataOutputStream(new BufferedOutputStream(Files.newOutputStream(p))); }
    static void i(DataOutputStream o,int v)throws IOException {o.writeInt(Integer.reverseBytes(v));}
    static void l(DataOutputStream o,long v)throws IOException {o.writeLong(Long.reverseBytes(v));}
    static void s(DataOutputStream o,int v)throws IOException {o.writeShort(Short.reverseBytes((short)v));}
    static void bits(DataOutputStream o,BitSet b,int n)throws IOException {
        if(b.length()>n)throw new IOException("Bit vector length mismatch");
        int words=(n+63)/64; long[] a=b.toLongArray(); l(o,n);l(o,words);
        for(int j=0;j<words;j++)l(o,j<a.length?a[j]:0);
    }
    static void chars(DataOutputStream o,char[] a)throws IOException {l(o,a.length);for(char c:a)s(o,c);}
    static void shorts(DataOutputStream o,short[] a)throws IOException {i(o,a.length);for(short c:a)s(o,c);}
    static int convert(Path src,Path dst,short[] left,short[] right)throws Exception {
        return convertFiles(src.resolve("yomi.dat.zip"),src.resolve("tango.dat.zip"),src.resolve("token.dat.zip"),dst,left,right);
    }
    static int convertFiles(Path yomi,Path tango,Path token,Path dst,short[] left,short[] right)throws Exception { return convertFiles(yomi,tango,token,dst,left,right,false); }
    static int convertFiles(Path yomi,Path tango,Path token,Path dst,short[] left,short[] right,boolean english)throws Exception {
        Path src=yomi;
        BitSet yb,yl,tb,tl,post;char[] yc,tc;int[] terms,nodes;short[] pos,cost;
        try(var in=read(yomi)){yb=(BitSet)in.readObject();yl=(BitSet)in.readObject();yc=(char[])in.readObject();terms=(int[])in.readObject();}
        try(var in=read(tango)){tb=(BitSet)in.readObject();tl=(BitSet)in.readObject();tc=(char[])in.readObject();}
        try(var in=read(token)){if(english){cost=(short[])in.readObject();pos=new short[cost.length];}else{pos=(short[])in.readObject();cost=(short[])in.readObject();}nodes=(int[])in.readObject();post=(BitSet)in.readObject();}
        if(pos.length!=cost.length||pos.length!=nodes.length||post.cardinality()!=pos.length||yl.cardinality()!=terms.length)throw new IOException("Invalid counts: "+src);
        if(terms.length==0)return 0;
        int yn=2*yb.cardinality(),tn=2*tb.cardinality();
        if(yc.length!=yb.cardinality()+1||tc.length!=tb.cardinality()+1)throw new IOException("Unexpected label count: "+src+" "+yc.length+"/"+yb.cardinality());
        int[] byNode=new int[yb.cardinality()];Arrays.fill(byNode,-1); boolean[] seen=new boolean[terms.length];
        int rank=0, idx=0;
        for(int p=yb.nextSetBit(0);p>=0;p=yb.nextSetBit(p+1),rank++)if(yl.get(p)){
            int term=terms[idx++]-1;if(term<0||term>=seen.length||seen[term])throw new IOException("Bad term id: "+src);seen[term]=true;byNode[rank]=term;
        }
        if(idx!=terms.length)throw new IOException("Leaf mismatch");
        for(int k=0;k<nodes.length;k++)if(pos[k]<0||pos[k]>=left.length||nodes[k]<-2||(nodes[k]>=0&&!tb.get(nodes[k])))throw new IOException("Invalid token: "+src+" #"+k);
        Files.createDirectories(dst);
        try(var o=out(dst.resolve("yomi_termid.louds"))){bits(o,yb,yn);bits(o,yl,yn);chars(o,yc);l(o,byNode.length);for(int v:byNode)i(o,v);}
        try(var o=out(dst.resolve("tango.louds"))){bits(o,tb,tn);bits(o,tl,tn);chars(o,tc);}
        try(var o=out(dst.resolve("token_array.bin"))){shorts(o,pos);shorts(o,cost);i(o,nodes.length);for(int v:nodes)i(o,v);bits(o,post,pos.length+terms.length+1);}
        try(var o=out(dst.resolve("pos_table.bin"))){shorts(o,left);for(short v:right)s(o,v);}
        System.out.println(src.getFileName()+"\t"+terms.length+"\t"+pos.length);return pos.length;
    }
    public static void main(String[] args)throws Exception {
        Path assets=Path.of(args[0]), dest=Path.of(args[1]);short[] left,right;
        try(var in=read(assets.resolve("pos_table.dat"))){left=(short[])in.readObject();right=(short[])in.readObject();}
        if(left.length!=right.length)throw new IOException("POS mismatch");
        convert(assets.resolve("system"),dest.resolve("mozc"),left,right);
        try(var z=new ZipInputStream(Files.newInputStream(assets.resolve("connectionId.dat.zip")))){if(z.getNextEntry()==null)throw new IOException("Missing matrix");Files.copy(z,dest.resolve("mozc/connection_single_column.bin"),StandardCopyOption.REPLACE_EXISTING);}
        long count=Files.size(dest.resolve("mozc/connection_single_column.bin"))/2;int dim=(int)Math.sqrt(count);
        if((long)dim*dim!=count)throw new IOException("Invalid matrix");
        for(int n=0;n<left.length;n++)if(left[n]<0||right[n]<0||left[n]>=dim||right[n]>=dim)throw new IOException("POS outside matrix");
        Path cats=assets.resolve("categories");int imported=0;long records=0;
        try(var paths=Files.walk(cats)){
            for(Path p:paths.filter(x->x.getFileName().toString().equals("yomi.dat.zip")).sorted().toList()){
                Path parent=p.getParent();int n=convert(parent,dest.resolve("android-categories").resolve(cats.relativize(parent)),left,right);if(n>0){imported++;records+=n;}
            }
        }
        System.out.println("categories="+imported+" tokens="+records+" matrix="+dim);
        importAux(assets,dest,left,right);
    }
    static void importAux(Path assets,Path dest,short[] left,short[] right)throws Exception {
        for(String name:List.of("emoji","emoticon","kotowaza","reading_correction","single_kanji","symbol")) {
            String suffix=name.equals("single_kanji")?"singleKanji":name;
            Path src=assets.resolve(name);convertFiles(src.resolve("yomi_"+suffix+".dat"),src.resolve("tango_"+suffix+".dat"),src.resolve("token_"+suffix+".dat"),dest.resolve("android-aux").resolve(name),left,right);
        }
        convert(assets.resolve("english_reading"),dest.resolve("android-aux/english_reading"),left,right);
        Path en=assets.resolve("english");convertFiles(en.resolve("reading.dat.zip"),en.resolve("word.dat"),en.resolve("token.dat.zip"),dest.resolve("android-english"),new short[]{0},new short[]{0},true);
    }
}
