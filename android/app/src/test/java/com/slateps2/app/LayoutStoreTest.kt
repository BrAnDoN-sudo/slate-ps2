package com.slateps2.app

import com.slateps2.app.data.LayoutStore
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class LayoutStoreTest {
    @Test
    fun jsonRoundTripPreservesControls() {
        val preset = LayoutStore.presetForName("Action")
        val json = LayoutStore.encodeJson(preset)
        val decoded = LayoutStore.decodeJson(json)
        assertEquals("Action", decoded.name)
        assertEquals(preset.controls.size, decoded.controls.size)
        assertTrue(decoded.controls.any { it.id == "l3" && it.visible })
    }
}
