package ch.plum.houseparty;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/** Terminates the dedicated :game process cleanly if the user swipes the task away from Recents. */
public class GameTaskService extends Service {
    @Override public IBinder onBind(Intent intent) { return null; }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        return START_NOT_STICKY;
    }

    @Override public void onTaskRemoved(Intent rootIntent) {
        stopSelf();
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}
