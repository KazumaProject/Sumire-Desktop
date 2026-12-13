package com.kazumaproject.markdownhelperkeyboard.converter.utility;
import java.math.BigDecimal;
import java.math.MathContext;
import java.math.RoundingMode;
import java.util.regex.Pattern;
import java.util.regex.Matcher;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.List;
public final class UtilityStdin {
    public static void main(String[] args) throws java.io.IOException {
        if (args.length != 0) return;
        StringBuilder b = new StringBuilder();
        for (;;) {
            int c = System.in.read();
            if (c == -1 || c == '\n') break;
            if (c == '\r') {
                int next = System.in.read();
                if (next != '\n' && next != -1) return;
                break;
            }
            if (b.length() >= 2048 || !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return;
            b.append((char)c);
        }
        if (b.length() < 4 || b.length() % 4 != 0) return;
        StringBuilder raw = new StringBuilder();
        for(int i=0;i<b.length();i+=4) raw.append((char)Integer.parseInt(b.substring(i,i+4),16));
        String text = raw.toString().trim();
        String extra = null;
        boolean calc = text.startsWith("=") || text.endsWith("=") || text.startsWith("＝") || text.endsWith("＝");
        if(calc && text.length()<=512) {
            String s=Normalizer.normalize(text,Normalizer.Form.NFKC).replace('×','*').replace('÷','/').replace('−','-');
            if(s.startsWith("=")!=s.endsWith("=")) {
                try {
                    Exact parser = new Exact(s.startsWith("=")?s.substring(1):s.substring(0,s.length()-1));
                    BigDecimal value = parser.sum().stripTrailingZeros();
                    if(parser.end() && Math.abs(value.scale())+value.precision()<=4096) extra=value.toPlainString();
                } catch(ArithmeticException|IllegalArgumentException ignored) {}
            }
        } else if(text.length()<=200) extra = formula(text);
        if(extra==null) {
            UtilityCliKt.main(new String[]{b.toString()});
            return;
        }
        var result=new UtilityCandidateProvider().provide(raw.toString(),new UtilityCandidateConfig());
        List<String> values=new ArrayList<>();
        for(var candidate:result.getCandidates()) values.add(candidate.getText());
        if(!values.contains(extra))values.add(extra);
        System.out.println(calc?"EXPLICIT_CALCULATION":"FORMULA");
        for(String value:values) {
            if(value.length()>4096)continue;
            StringBuilder hex=new StringBuilder();
            for(char c:value.toCharArray())hex.append(Integer.toHexString(65536+c),1,5);
            System.out.println(hex);
        }
    }

    private static String formula(String s) {
        Matcher m=Pattern.compile("\\\\binom\\{([a-zA-Z0-9+ -]+)\\}\\{([a-zA-Z0-9+ -]+)\\}").matcher(s);
        if(m.matches())return "C("+m.group(1)+", "+m.group(2)+")";
        m=Pattern.compile("\\\\begin\\{(p|b|v|B|V|)matrix\\}(.+)\\\\end\\{\\1matrix\\}").matcher(s);
        if(m.matches()){
            String[] rows=m.group(2).split(Pattern.quote("\\\\"),-1);
            String braces=switch(m.group(1)){case "p" -> "()";case "v" -> "||";case "V" -> "‖‖";case "B" -> "{}";default -> "[]";};
            int width=-1;
            List<String> lines=new ArrayList<>();
            for(String row:rows) {
                String[] cells=row.split("&",-1);
                if(width!=-1&&width!=cells.length)return null;
                width=cells.length;
                for(int i=0;i<width;i++) {
                    cells[i]=cells[i].trim();
                    if(!cells[i].matches("[a-zA-Z0-9α-ωΑ-Ω()+./* -]+"))return null;
                }
                lines.add(String.join(", ",cells));
            }
            return braces.charAt(0)+String.join("; ",lines)+braces.charAt(1);
        }
        m=Pattern.compile("\\\\(int|sum|prod)_([0-9a-z]|\\{[a-z0-9=+-]+\\})\\^([0-9a-z]|\\{[a-z0-9+-]+\\})\\s*(.+)").matcher(s);
        if(m.matches()) {
            String op=switch(m.group(1)){case "sum" -> "∑";case "prod" -> "∏";default -> "∫";};
            String body=m.group(4);
            if(!body.matches("[a-zA-Z0-9 .()+*/^=-]+"))return null;
            return op+"["+m.group(2).replaceAll("[{}]","")+", "+m.group(3).replaceAll("[{}]","")+"] "+body.replaceAll("\\^2(?![0-9])","²").replaceAll("\\^3(?![0-9])","³");
        }
        return null;
    }

    private static final class Exact {
        final String s;
        int pos;
        Exact(String input){s=input;}
        boolean end(){skip();return pos==s.length();}
        void skip(){while(pos<s.length()&&Character.isWhitespace(s.charAt(pos)))pos++;}
        boolean eat(char c){if(!end()&&s.charAt(pos)==c){pos++;return true;}return false;}
        BigDecimal bounded(BigDecimal n) {
            if(n.precision()>4096 || Math.abs(n.scale())>4096)throw new ArithmeticException();
            return n;
        }
        BigDecimal sum(){
            BigDecimal n=product();
            for(;;) {
                if(eat('+'))n=bounded(n.add(product()));
                else if(eat('-'))n=bounded(n.subtract(product()));
                else return n;
            }
        }
        BigDecimal product(){
            BigDecimal n=unary();
            for(;;) {
                if(eat('*'))n=bounded(n.multiply(unary()));
                else if(eat('/')) {
                    BigDecimal d=unary();
                    try{n=bounded(n.divide(d));}
                    catch(ArithmeticException e){n=bounded(n.divide(d,new MathContext(100,RoundingMode.HALF_EVEN)));}
                } else return n;
            }
        }
        BigDecimal unary(){
            if(eat('-'))return unary().negate();
            if(eat('+'))return unary();
            BigDecimal n;
            if(eat('(')){
                n=sum();
                if(!eat(')'))throw new IllegalArgumentException();
            }else{
                int start=pos;
                while(pos<s.length()&&"0123456789.".indexOf(s.charAt(pos))>=0)pos++;
                n=new BigDecimal(s.substring(start,pos));
            }
            if(eat('!')){
                int k=n.intValueExact();
                if(k<0||k>1000)throw new ArithmeticException();
                n=BigDecimal.ONE;
                for(int i=2;i<=k;i++)n=n.multiply(BigDecimal.valueOf(i));
            }
            if(eat('^')){
                int power=unary().intValueExact();
                if(power<0||power>1000||n.precision()*power>8192)throw new ArithmeticException();
                n=bounded(n.pow(power));
            }
            return n;
        }
    }
}
