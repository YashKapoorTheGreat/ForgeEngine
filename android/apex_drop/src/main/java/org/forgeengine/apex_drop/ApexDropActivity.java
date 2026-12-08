package org.forgeengine.apex_drop;

import org.libsdl.app.SDLActivity;

public class ApexDropActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "apex_drop" };
    }
}
