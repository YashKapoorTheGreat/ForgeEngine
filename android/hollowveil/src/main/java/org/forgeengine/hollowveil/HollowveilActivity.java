package org.forgeengine.hollowveil;

import org.libsdl.app.SDLActivity;

public class HollowveilActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "hollowveil" };
    }
}
