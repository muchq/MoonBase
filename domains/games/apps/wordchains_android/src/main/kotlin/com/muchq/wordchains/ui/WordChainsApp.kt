package com.muchq.wordchains.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.lifecycle.compose.LifecycleResumeEffect
import com.muchq.wordchains.Screen
import com.muchq.wordchains.WordChains

@Composable
fun WordChainsApp(app: WordChains) = WordChainsTheme {
    LifecycleResumeEffect(app) {
        app.refreshDay()
        onPauseOrDispose {}
    }
    BackHandler(enabled = app.screen != Screen.Menu && app.screen != Screen.Loading, onBack = app::menu)
    Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
        when (val screen = app.screen) {
            Screen.Loading -> Box(contentAlignment = Alignment.Center) { CircularProgressIndicator() }
            Screen.Menu -> MenuScreen(app)
            Screen.Playing -> GameScreen(app)
            Screen.Help -> HelpScreen(app::menu)
            is Screen.Solved -> ResultScreen(app, screen.result)
        }
    }
}
