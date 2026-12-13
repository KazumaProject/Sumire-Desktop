package com.kazumaproject.markdownhelperkeyboard.converter.utility

// Private, bounded CLI bridge for Desktop. Arguments and output are UTF-16 hex,
// so no shell quoting, tabs or newlines from candidate text enter the protocol.
fun main(args: Array<String>) {
    if (args.size != 1 || args[0].length !in 4..2048 || args[0].length % 4 != 0) return
    val input = runCatching { args[0].chunked(4).map { it.toInt(16).toChar() }.joinToString("") }.getOrNull() ?: return
    val result = runCatching { UtilityCandidateProvider().provide(input) }.getOrNull() ?: return
    println(result.trigger.name)
    for (candidate in result.candidates.take(24)) {
        if (candidate.text.length > 512) continue
        println(candidate.text.map { it.code.toString(16).padStart(4, '0') }.joinToString(""))
    }
}
