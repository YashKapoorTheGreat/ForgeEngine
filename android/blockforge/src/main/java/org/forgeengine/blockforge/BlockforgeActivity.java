package org.forgeengine.blockforge;

import org.libsdl.app.SDLActivity;

public class BlockforgeActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "blockforge" };
    }
}
