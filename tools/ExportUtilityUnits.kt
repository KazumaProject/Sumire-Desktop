package com.kazumaproject.markdownhelperkeyboard.converter.utility
fun main(){
 val targets=UtilityCandidateConfig.defaultUnitTargets().values.flatten().associate { it.unitId to (it.precision as Precision.SignificantDigits).digits }
 fun w(s:String)="L\""+s.replace("\\","\\\\").replace("\"","\\\"")+"\""
 for(u in UnitRegistry.Default.units){
   val p=targets[u.id]?:0
   println("    {${w(u.id.value)},${w(u.category.name)},${w(u.symbol)},${u.factorToBase.toPlainString().let{if("." in it)it else "$it.0"}}L,${u.offsetToBase.toPlainString().let{if("." in it)it else "$it.0"}}L,$p,{${(u.exactAliases+u.symbol).joinToString(","){w(it)}}},{${u.wordAliases.joinToString(","){w(it)}}}},")
 }
 println("// target order")
 for((category, ts) in UtilityCandidateConfig.defaultUnitTargets()) println("// ${category}: ${ts.joinToString(" "){it.unitId.value}}")
}
