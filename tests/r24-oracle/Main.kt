import com.kazumaproject.markdownhelperkeyboard.joint_ime.*
import com.kazumaproject.markdownhelperkeyboard.converter.candidate.*
fun main(){
 while(true){val line=readLine()?:break;val f=line.split(' ');val n=f[0].toInt();val ext=f[1]=="1";val right=f[2]=="1";val len=f[3].toInt();val c=mutableListOf<RerankCandidateInput>();val lm=FloatArray(n)
 for(i in 0 until n){val v=readLine()!!.split(' ');val ch=v[0].toInt();val cost=v[1].toInt();val edit=v[2].toFloat();val extra=v[3].toInt();val pin=v[4]=="1";val stand=v[5]=="1";lm[i]=v[6].toFloat();val surf="候補"+('A'+i);val reading=if(ch==0)"はし" else "ほし";val mask=if(extra>0)4 else if(ch==1)1 else if(ch==2||ch==3)2 else 0;c.add(RerankCandidateInput(Candidate(surf,score=cost,correctionMask=mask),surf,reading,cost,edit,extra,pin,stand,if(ch==3)CandidatePoolBucket.LAYER_B_NEURAL else CandidatePoolBucket.LAYER_A_BASE))}
 val out=JointCandidateFusion.fuseAndRank(c,lm,hasExternalContext=ext,rawInputLength=len,hasRightContext=right)!!;println(out.joinToString(","){(it.input.surface.last()-'A').toString()})
 }
}
