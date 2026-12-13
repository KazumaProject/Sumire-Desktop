package com.kazumaproject.markdownhelperkeyboard.converter.utility
fun main(){val provider=UtilityCandidateProvider();generateSequence(::readLine).forEach{println(provider.provide(it).candidates.joinToString("\t"){it.text})}}
