package dev.nv.manager

import android.app.*
import android.content.Intent
import android.os.*
import android.hardware.SensorManager

class CompassService:Service(){
    companion object { var deliver:((Int)->Unit)?=null }
    private val sensors by lazy { getSystemService(SensorManager::class.java) }
    private val handler=Handler(Looper.getMainLooper())
    private var lastDirection=0
    private var lastSample=0L
    private val compass=object:android.hardware.SensorEventListener{
        private val matrix=FloatArray(9)
        override fun onAccuracyChanged(s:android.hardware.Sensor?,quality:Int){if(quality==0)lastSample=0}
        override fun onSensorChanged(e:android.hardware.SensorEvent){
            if(e.accuracy==0){lastSample=0;return}
            android.hardware.SensorManager.getRotationMatrixFromVector(matrix,e.values)
            // Horizontal projection of the handset's top edge, in east/north coordinates.
            if(Math.hypot(matrix[1].toDouble(),matrix[4].toDouble())<0.15){lastSample=0;return}
            lastDirection=((Math.toDegrees(Math.atan2(matrix[1].toDouble(),matrix[4].toDouble()))+360.5).toInt())%360
            lastSample=SystemClock.elapsedRealtime()
        }
    }
    private val tick=object:Runnable{
        override fun run(){
            if(deliver==null){stopSelf();return}
            if(lastSample!=0L && SystemClock.elapsedRealtime()-lastSample<1500)deliver?.invoke(lastDirection)
            handler.postDelayed(this,450)
        }
    }
    override fun onBind(intent:Intent?)=null
    override fun onStartCommand(intent:Intent?,flags:Int,startId:Int):Int{
        val nm=getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel("compass","나침반 HUD",NotificationManager.IMPORTANCE_LOW))
        val open=Intent(this,Main::class.java).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        val tap=PendingIntent.getActivity(this,103,open,PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val note=Notification.Builder(this,"compass").setContentTitle("Device Manager · 나침반 HUD")
            .setContentText("휴대폰 방위를 기기로 전송 중").setSmallIcon(android.R.drawable.ic_menu_compass)
            .setContentIntent(tap).setOngoing(true).build()
        startForeground(103,note,android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        handler.removeCallbacks(tick)
        val sensor=sensors.getDefaultSensor(android.hardware.Sensor.TYPE_ROTATION_VECTOR)
        if(deliver==null || sensor==null || !sensors.registerListener(compass,sensor,SensorManager.SENSOR_DELAY_UI))stopSelf()
        else handler.post(tick)
        return START_NOT_STICKY
    }
    override fun onDestroy(){handler.removeCallbacks(tick);sensors.unregisterListener(compass);stopForeground(STOP_FOREGROUND_REMOVE);super.onDestroy()}
}
