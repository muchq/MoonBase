package com.muchq.wordchains

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import com.muchq.wordchains.ui.WordChainsApp

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val wordChains = (application as WordChainsApplication).wordChains
        setContent { WordChainsApp(wordChains) }
    }
}
