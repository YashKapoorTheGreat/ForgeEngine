package org.forgeengine.peakclimber;

import org.libsdl.app.SDLActivity;

public class PeakClimberActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "peak_climber" };
    }
}
