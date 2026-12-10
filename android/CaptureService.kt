package dev.nv.manager

import android.app.*
import android.bluetooth.*
import android.content.*
import android.graphics.Color
import android.os.*
import java.util.UUID

class CaptureService:Service(){
    companion object {
        val photoId=UUID.fromString("69510c03-2773-41bc-9ca1-69398d06922a")
        private var link:BluetoothGatt?=null
        private var detached=false
        var active:CaptureService?=null
            private set
        var observer:((String,Boolean)->Unit)?=null
        var message=""
            private set
        fun owns(g:BluetoothGatt?)=g!=null && link===g
        fun detach(g:BluetoothGatt?):Boolean {
            if(!owns(g))return false
            detached=true
            return true
        }
        fun launch(ctx:Context,g:BluetoothGatt){
            check(link==null)
            link=g;detached=false;message="캡처 시작 중"
            try {ctx.startForegroundService(Intent(ctx,CaptureService::class.java))}
            catch(e:RuntimeException){link=null;message="";throw e}
        }
        val busy get()=link!=null
    }
    private val gatt get()=link
    private val service=UUID.fromString("69510c00-2773-41bc-9ca1-69398d06922a")
    private val handler=Handler(Looper.getMainLooper())
    private val timeout=Runnable {photoError()}
    private fun arm(){handler.removeCallbacks(timeout);handler.postDelayed(timeout,60000)}
    private var running=false
    private var photo:ByteArray?=null
    private var offset=0
    private var starting=true
    private var captureDeadline=0L
    private var wake:PowerManager.WakeLock?=null
    private val notifications get()=getSystemService(NotificationManager::class.java)
    private fun notice(text:String,percent:Int):Notification {
        val open=Intent(this,Main::class.java).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        val tap=PendingIntent.getActivity(this,0,open,PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        val b=Notification.Builder(this,"capture").setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle("Device Manager · 사진 저장").setContentText(text).setContentIntent(tap)
            .setOnlyAlertOnce(true).setOngoing(percent>=0).setAutoCancel(percent<0)
        if(percent>=0)b.setProgress(100,percent,false)
        return b.build()
    }
    override fun onBind(intent:Intent?)=null
    override fun onStartCommand(intent:Intent?,flags:Int,startId:Int):Int{
        notifications.createNotificationChannel(NotificationChannel("capture","사진 저장",NotificationManager.IMPORTANCE_LOW))
        startForeground(101,notice("기기에서 사진 받는 중",0),android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        if(running)return START_NOT_STICKY
        if(link==null){stopForeground(STOP_FOREGROUND_REMOVE);stopSelf();return START_NOT_STICKY}
        active=this;running=true;offset=0;starting=true;photo=ByteArray(240*240*2)
        captureDeadline=SystemClock.elapsedRealtime()+180000
        wake=getSystemService(PowerManager::class.java).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,"DeviceManager:Capture").apply{acquire(185000)}
        progress(0);photoCommand("START");return START_NOT_STICKY
    }
    private fun progress(percent:Int){
        message="사진 전송 중 · $percent%"
        notifications.notify(101,notice(message,percent));observer?.invoke(message,false)
    }
    fun written(g:BluetoothGatt,c:BluetoothGattCharacteristic,s:Int){
        if(!running || g!==link)return
        if(s!=0)finish("캡처 명령 실패 · BLE 상태 $s") else if(starting){starting=false;nextChunk()} else if(!g.readCharacteristic(c))photoError()
    }
    fun lost(g:BluetoothGatt){if(owns(g))finish("기기 연결이 끊겨 사진을 저장하지 못했습니다")}
    private fun finish(text:String){
        if(active!==this)return
        running=false;handler.removeCallbacksAndMessages(null);photo=null
        wake?.let{if(it.isHeld)it.release()};wake=null
        if(detached)link?.close()
        link=null;active=null;message=text
        stopForeground(STOP_FOREGROUND_REMOVE)
        notifications.notify(102,notice(text,-1));observer?.invoke(text,true);stopSelf()
    }
    override fun onDestroy(){if(running)finish("사진 전송 중단");super.onDestroy()}
    private fun photoCommand(value:String){
        val g=gatt?:return
        val c=g.getService(service)?.getCharacteristic(photoId)
        if(c==null || SystemClock.elapsedRealtime()>captureDeadline){photoError();return}
        c.value=value.toByteArray();c.writeType=BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        if(!g.writeCharacteristic(c))photoError() else arm()
    }
    private fun nextChunk(){photoCommand("P%05X".format(java.util.Locale.ROOT,offset))}
    private fun photoError(){finish("캡처 실패 · 저장되지 않았습니다")}
    fun photoRead(g:BluetoothGatt,v:ByteArray,s:Int){
        if(g!==gatt || !running)return
        val data=photo?:return
        if(s!=0){finish("캡처 데이터 읽기 실패 · BLE 상태 $s");return}
        if(v.isEmpty()){photoError();return}
        if(v.size==1 && v[0].toInt()==0){handler.postDelayed({if(g===gatt && running)nextChunk()},50);return}
        if(v.size<5 || v[0].toInt()!=1){photoError();return}
        val pos=((v[1].toInt() and 255) shl 16) or ((v[2].toInt() and 255) shl 8) or (v[3].toInt() and 255)
        if(pos!=offset || v.size-4!=minOf(160,data.size-offset)){photoError();return}
        v.copyInto(data,offset,4);offset+=v.size-4
        if(offset<data.size){
            if(offset%11520==0){progress(offset*100/data.size)}
            nextChunk();return
        }
        handler.removeCallbacks(timeout)
        val result=runCatching {
            val rgb=IntArray(240*240){i->
                val pixel=((data[2*i].toInt() and 255) shl 8) or (data[2*i+1].toInt() and 255)
                Color.rgb((pixel ushr 11)*255/31,((pixel ushr 5) and 63)*255/63,(pixel and 31)*255/31)
            }
            val bitmap=android.graphics.Bitmap.createBitmap(rgb,240,240,android.graphics.Bitmap.Config.ARGB_8888)
            val media=android.provider.MediaStore.Images.Media.EXTERNAL_CONTENT_URI
            val values=android.content.ContentValues().apply {
                put("_display_name","NightVision_"+System.currentTimeMillis()+".png");put("mime_type","image/png")
                put("relative_path","Pictures/NightVision");put("is_pending",1)
            }
            val uri=checkNotNull(contentResolver.insert(media,values))
            try {
                checkNotNull(contentResolver.openOutputStream(uri)).use { check(bitmap.compress(android.graphics.Bitmap.CompressFormat.PNG,100,it)) }
                values.clear();values.put("is_pending",0);check(contentResolver.update(uri,values,null,null)==1)
            } catch(t:Exception){contentResolver.delete(uri,null,null);throw t}
            finally {bitmap.recycle()}
        }
        finish(if(result.isSuccess)"갤러리에 저장됨 · Pictures/NightVision" else "갤러리 저장 실패")
    }
}

