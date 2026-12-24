package io.github.justjinx_afk.discscope;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

/** Opens DiscScope again from a fresh start. It runs in a process of its own, so it outlives the old one. */
public class RestartActivity extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        int old = getIntent().getIntExtra("old", 0);
        if (old > 0) Process.killProcess(old);
    }

    // Android only lets an app that's on the screen open another screen, so wait until this one is.
    @Override protected void onResume() {
        super.onResume();
        getWindow().getDecorView().postDelayed(() -> {
            startActivity(new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            finish();
        }, 400);
    }
}
