/* Sumire Android 1.7.182 system user dictionary wire format (MIT).
 * Derived from SystemUserDictionaryBuilder, Converter[WithTermId], TokenArray.
 * Java 17+, standard library only. TSV: yomi, left, right, score, surface.
 */
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

public class SystemDictionaryDat {
    static final int MAX_NODES=2_000_000, MAX_ROWS=200_000, MAX_BYTES=64*1024*1024;
    static Path file(Path dir,String name){return dir.resolve(name+"_system_user_dictionary.dat");}
    static ObjectInputStream input(Path p) throws IOException {
        if(Files.size(p)>MAX_BYTES)throw new IOException("DAT too large");
        var in=new ObjectInputStream(new BufferedInputStream(Files.newInputStream(p)));
        in.setObjectInputFilter(ObjectInputFilter.Config.createFilter("maxbytes=67108864;maxarray=2000000;maxdepth=5;maxrefs=40;java.util.BitSet;[J;[I;[C;[S;!*"));
        return in;
    }
    static ObjectOutputStream output(Path p)throws IOException{return new ObjectOutputStream(new BufferedOutputStream(Files.newOutputStream(p)));}
    static void require(boolean b,String reason)throws IOException{if(!b)throw new IOException(reason);}
    static void text(String s,int max)throws IOException{require(!s.isEmpty()&&s.length()<=max&&s.chars().noneMatch(c->c==0||c==9||c==10||c==13),"invalid word");}
    record Row(String y,int l,int r,int c,String w){}
    static void validate(Row r)throws IOException{ text(r.y,128);text(r.w,256);require(r.l>=0&&r.l<=2671&&r.r>=0&&r.r<=2671&&r.c>=-32768&&r.c<=32767,"invalid ID or score"); }
    static class Node { final TreeMap<Character,Node> children=new TreeMap<>(); int term=0,pos; }
    static class Trie {
        Node root=new Node(); int count=1;
        void insert(String s,int term)throws IOException {Node n=root;for(char c:s.toCharArray()){Node next=n.children.get(c);if(next==null){require(++count<=MAX_NODES,"too many trie nodes");next=new Node();n.children.put(c,next);}n=next;}n.term=term;}
        int position(String s){Node n=root;for(char c:s.toCharArray())n=n.children.get(c);return n.pos;}
        void write(Path p,boolean readings)throws IOException {
            BitSet b=new BitSet(),leaf=new BitSet();b.set(0);StringBuilder labels=new StringBuilder("  ");ArrayList<Integer> terms=new ArrayList<>();ArrayDeque<Node> q=new ArrayDeque<>();q.add(root);int pos=2;
            while(!q.isEmpty()){Node n=q.remove();for(var e:n.children.entrySet()){Node child=e.getValue();child.pos=pos;b.set(pos);labels.append(e.getKey());if(child.term!=0){leaf.set(pos);terms.add(child.term);}q.add(child);pos++;}pos++;}
            try(var out=output(p)){out.writeObject(b);out.writeObject(leaf);out.writeObject(labels.toString().toCharArray());if(readings)out.writeObject(terms.stream().mapToInt(Integer::intValue).toArray());}
        }
    }
    static String kata(String s){StringBuilder b=new StringBuilder();for(char c:s.toCharArray())b.append(c>=0x3041&&c<=0x3094?(char)(c+0x60):c);return b.toString();}
    static void build(Path tsv,Path dir)throws Exception {
        require(Files.size(tsv)<=MAX_BYTES,"TSV too large");Files.createDirectories(dir);
        TreeMap<String,List<Row>> groups=new TreeMap<>(Comparator.comparingInt(String::length).thenComparing(Comparator.naturalOrder()));Set<List<Object>> seen=new HashSet<>();int total=0;
        try(var lines=Files.newBufferedReader(tsv,StandardCharsets.UTF_8)){String line;while((line=lines.readLine())!=null){if(line.isEmpty()||(line.startsWith("#")&&!line.contains("\t")))continue;String[] a=line.split("\t",-1);require(a.length==5&&++total<=MAX_ROWS,"invalid row count or columns");Row r=new Row(a[0],Integer.parseInt(a[1]),Integer.parseInt(a[2]),Integer.parseInt(a[3]),a[4]);validate(r);require(seen.add(List.of(r.y,r.w,r.l,r.r)),"duplicate dictionary row");groups.computeIfAbsent(r.y,k->new ArrayList<>()).add(r);}}
        require(total>0,"empty dictionary has no compiled ZIP");Trie y=new Trie(),w=new Trie();LinkedHashMap<Integer,Integer> pairs=new LinkedHashMap<>();int term=0;
        for(var e:groups.entrySet()){y.insert(e.getKey(),++term);for(Row r:e.getValue()){if(!r.w.equals(r.y)&&!r.w.equals(kata(r.y)))w.insert(r.w,1);int k=r.l*2672+r.r;if(!pairs.containsKey(k)){require(pairs.size()<32768,"too many POS pairs for short index");pairs.put(k,pairs.size());}}}
        y.write(file(dir,"yomi"),true);w.write(file(dir,"tango"),false);
        short[] pos=new short[total],cost=new short[total],left=new short[pairs.size()],right=new short[pairs.size()];int[] nodes=new int[total];BitSet bits=new BitSet();int p=0,i=0;
        for(var e:pairs.entrySet()){left[e.getValue()]=(short)(e.getKey()/2672);right[e.getValue()]=(short)(e.getKey()%2672);}
        for(var rs:groups.values()){p++;for(Row r:rs){bits.set(p++);pos[i]=(short)(int)pairs.get(r.l*2672+r.r);cost[i]=(short)r.c;nodes[i++]=r.w.equals(r.y)?-2:r.w.equals(kata(r.y))?-1:w.position(r.w);}}
        try(var o=output(file(dir,"token"))){o.writeObject(pos);o.writeObject(cost);o.writeObject(nodes);o.writeObject(bits);}
        try(var o=output(file(dir,"pos_table"))){o.writeObject(left);o.writeObject(right);}
        try(var o=output(file(dir,"meta"))){o.writeInt(total);o.writeLong(System.currentTimeMillis());}
    }
    static class Decoded {
        BitSet b,leaf;char[] labels;int[] terms,parents,rank,positions;
        Decoded(Path f,boolean reading)throws Exception{
            try(var in=input(f)){b=(BitSet)in.readObject();leaf=(BitSet)in.readObject();labels=(char[])in.readObject();terms=reading?(int[])in.readObject():null;}
            int n=b.cardinality();require(n>=1&&n<=MAX_NODES&&b.get(0)&&!b.get(1)&&b.length()<=2*n&&labels.length==n+1&&!leaf.get(0)&&leaf.length()<=2*n,"invalid LOUDS header");
            if(reading)require(terms.length==leaf.cardinality()&&terms.length<=MAX_ROWS,"invalid term count");
            BitSet bad=(BitSet)leaf.clone();bad.andNot(b);require(bad.isEmpty(),"leaf outside node");
            parents=new int[n];rank=new int[2*n];positions=new int[n];Arrays.fill(rank,-1);rank[0]=0;int p=2,next=1;
            for(int parent=0;parent<n;parent++){require(parent<next,"disconnected LOUDS");while(p<2*n&&b.get(p)){require(next<n,"too many nodes");parents[next]=parent;positions[next]=p;rank[p++]=next++;}require(p<=2*n,"missing node terminator");p++;}
            require(next==n&&p==2*n+1,"invalid LOUDS topology");
        }
        String word(int pos,int limit)throws IOException{require(pos>=2&&pos<rank.length&&rank[pos]>0&&leaf.get(pos),"not a terminal node");StringBuilder rev=new StringBuilder();for(int r=rank[pos];r>0;r=parents[r]){require(rev.length()<limit,"word too long");rev.append(labels[r+1]);} // reverse UTF-16 code units without StringBuilder.reverse surrogate correction
            char[] a=new char[rev.length()];for(int i=0;i<a.length;i++)a[i]=rev.charAt(a.length-1-i);return new String(a);}
    }
    static void decode(Path dir,Path tsv)throws Exception {
        Decoded y=new Decoded(file(dir,"yomi"),true),w=new Decoded(file(dir,"tango"),false);short[] pos,cost,left,right;int[] nodes;BitSet bits;
        try(var in=input(file(dir,"token"))){pos=(short[])in.readObject();cost=(short[])in.readObject();nodes=(int[])in.readObject();bits=(BitSet)in.readObject();}
        try(var in=input(file(dir,"pos_table"))){left=(short[])in.readObject();right=(short[])in.readObject();}
        int n=nodes.length,m=y.terms.length;require(n>0&&n<=MAX_ROWS&&m>0&&m<=n&&pos.length==n&&cost.length==n&&bits.cardinality()==n&&bits.length()<=n+m&&!bits.get(0)&&left.length==right.length&&left.length<=32768,"invalid token table");
        String[] readings=new String[m];int j=0;for(int p=y.leaf.nextSetBit(0);p>=0;p=y.leaf.nextSetBit(p+1)){int id=y.terms[j++]-1;require(id>=0&&id<m&&readings[id]==null,"invalid term ID");readings[id]=y.word(p,128);}
        int p=0,i=0;try(var out=Files.newBufferedWriter(tsv,StandardCharsets.UTF_8)){for(String reading:readings){require(!bits.get(p++),"missing token boundary");int start=i;while(p<n+m&&bits.get(p)){require(i<n&&pos[i]>=0&&pos[i]<left.length,"invalid POS");String surface=nodes[i]==-2?reading:nodes[i]==-1?kata(reading):w.word(nodes[i],256);Row r=new Row(reading,left[pos[i]],right[pos[i]],cost[i],surface);validate(r);out.write(r.y+"\t"+r.l+"\t"+r.r+"\t"+r.c+"\t"+r.w+"\n");i++;p++;}require(i>start,"empty reading group");}require(i==n&&p==n+m,"token count mismatch");}
    }
    public static void main(String[] args)throws Exception{if(args.length!=3)throw new IllegalArgumentException("build TSV DIR | decode DIR TSV");if(args[0].equals("build"))build(Path.of(args[1]),Path.of(args[2]));else if(args[0].equals("decode"))decode(Path.of(args[1]),Path.of(args[2]));else throw new IllegalArgumentException("unknown mode");}
}
