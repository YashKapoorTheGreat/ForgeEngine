package org.forgeengine.metrodash;

import org.libsdl.app.SDLActivity;

public class MetroDashActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "metro_dash" };
    }
}
