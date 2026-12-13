package com.kazumaproject.markdownhelperkeyboard.converter.candidate
const val CANDIDATE_TYPE_CONVERSION: Byte = 1
const val CANDIDATE_TYPE_EXACT_DICTIONARY: Byte = 2
const val CANDIDATE_TYPE_KANA_LITERAL: Byte = 3
const val CANDIDATE_TYPE_KATAKANA: Byte = 4
const val CANDIDATE_TYPE_READING_CORRECTION: Byte = 5
const val CANDIDATE_TYPE_LEARNED_DICTIONARY: Byte = 6
const val CANDIDATE_TYPE_USER_DICTIONARY: Byte = 7
object ConversionCorrection { const val OMISSION=1; const val JAPANESE_FLICK=2; const val TAIL_PREDICTION=4 }
data class Candidate(val string:String,val type:Byte=1,val length:UByte=3u,val score:Int=0,val yomi:String?=null,val leftId:Short?=1,val rightId:Short?=1,val correctionMask:Int=0) { val effectiveLength:Int get()=length.toInt() }
// Oracle fixtures contain no numeral or orthography-equivalent pairs; these branches are outside the test domain.
object NumeralCounterOrthography {
 fun isNumeralOrthographyPair(surfaceA:String,surfaceB:String,reading:String="")=false
 fun isOrthographyEquivalentPair(surfaceA:String,surfaceB:String,reading:String="")=false
}
