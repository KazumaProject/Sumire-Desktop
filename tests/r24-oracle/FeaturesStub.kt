package com.kazumaproject.markdownhelperkeyboard.joint_ime
import com.kazumaproject.markdownhelperkeyboard.converter.candidate.Candidate
enum class CandidatePoolBucket { LAYER_A_BASE,LAYER_A_TAIL_PREDICTION,LAYER_B_NEURAL }
data class RerankCandidateInput(val candidate:Candidate,val surface:String,val reading:String,val viterbiCost:Int,val typoChannelCost:Float,val predictedExtraChars:Int,val isUserOrLearnedExact:Boolean,val isStandaloneUnigram:Boolean,val sourceBucket:CandidatePoolBucket=CandidatePoolBucket.LAYER_A_BASE,val isLearnedExactOnly:Boolean=false,val alternateHypotheses:List<RerankCandidateInput> = emptyList())
