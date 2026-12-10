package dev.nv.manager

import android.Manifest
import android.app.*
import android.os.*
import android.bluetooth.*
import android.bluetooth.le.*
import android.content.pm.PackageManager
import android.graphics.Color
import android.view.*
import android.widget.*
import java.util.UUID

class Main : Activity() {
    private val service = UUID.fromString("69510c00-2773-41bc-9ca1-69398d06922a")
    private val extendedId=UUID.fromString("69510c04-2773-41bc-9ca1-69398d06922a")
    private val stateId = UUID.fromString("69510c01-2773-41bc-9ca1-69398d06922a")
    private val commandId = UUID.fromString("69510c02-2773-41bc-9ca1-69398d06922a")
    private val adapter get() = getSystemService(BluetoothManager::class.java).adapter
    private val handler = Handler(Looper.getMainLooper())
    private val found = linkedMapOf<String,Pair<BluetoothDevice,String>>()
    private val permissionsNeeded = arrayOf(Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT)
    private var gatt: BluetoothGatt? = null
    private var fields = emptyList<String>()
    private var current: BluetoothDevice? = null
    private var pending = ""
    private var tab = 0
    private var scanning = false
    private var status = ""
    private lateinit var body: LinearLayout
    private val stop = Runnable { stopScan(); redraw() }
    private val timeout = Runnable { disconnect("응답 시간 초과 · 다시 연결해 주세요") }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor=color("#191C1F")
        redraw()
    }
    private fun color(s:String)=Color.parseColor(s)
    private fun dp(n:Int)=(resources.displayMetrics.density*n+0.5f).toInt()
    private fun label(s:String, accent:Boolean=false) {
        body.addView(TextView(this).apply {
            text=s; textSize=15f; setTextColor(color(if(accent) "#91B0C9" else "#E2E6E8"))
            setPadding(dp(12),dp(7),dp(12),dp(7))
        })
    }
    private fun row(s:String, enabled:Boolean=true, action:()->Unit={}) {
        body.addView(Button(this).apply {
            text=s; isAllCaps=false; gravity=Gravity.START or Gravity.CENTER_VERTICAL
            isEnabled=enabled; setBackgroundColor(color("#25282B")); setOnClickListener { action() }
        })
        body.addView(View(this).apply { setBackgroundColor(color("#414548")) },-1,dp(1))
    }
    private fun toggle(s:String, key:String, index:Int) {
        body.addView(Switch(this).apply {
            text=s; isChecked=fields[index]=="1"; isEnabled=pending.isEmpty()
            setPadding(dp(12),dp(8),dp(12),dp(8))
            setOnCheckedChangeListener { _,on -> send(key+if(on)"1" else "0") }
        })
    }
    private fun redraw() {
        val sc=ScrollView(this)
        sc.setBackgroundColor(color("#191C1F"))
        sc.setOnApplyWindowInsetsListener { v,i ->
            val b=i.getInsets(WindowInsets.Type.systemBars()); v.setPadding(b.left,b.top,b.right,b.bottom); i
        }
        body=LinearLayout(this).apply { orientation=LinearLayout.VERTICAL; setPadding(dp(8),0,dp(8),dp(8)) }
        sc.addView(body); setContentView(sc)
        if(current!=null) row("‹   기기 목록") { leave() }
        label("Device Manager",true)
        if(status.isNotBlank()) {
            label(status)
            val statusText=body.getChildAt(body.childCount-1) as TextView
            statusText.setBackgroundColor(color("#222629"))
            if(gatt!=null && fields.size>=8) statusText.setTextColor(color("#88AB91"))
        }
        if(current==null) {
            row(if(scanning)"검색 중 · 중지" else "주변 기기 검색") { if(scanning){stopScan();redraw()} else scan() }
            found.forEach { (id,p) -> row(p.second+"    "+id+"    미연결") { connect(p.first) } }
            return
        }
        if(fields.size<8) {
            row("재연결"){ current?.let { connect(it) } }; return
        }
        label(fields[7]); label(fields[0]+"    "+fields[1]+"    "+fields[2],true)
        val tabs=LinearLayout(this); body.addView(tabs)
        listOf("기기 설정","기기 정보","유지 관리").forEachIndexed { i,t ->
            tabs.addView(Button(this).apply { text=t;textSize=13f;isEnabled=i!=tab;setOnClickListener{ tab=i;redraw() } },LinearLayout.LayoutParams(0,-2,1f))
        }
        when(tab) {
            0 -> {
                label("일반 설정",true)
                row("기기 이름 변경    "+fields[7],pending.isEmpty()) {
                    val input=EditText(this).apply { setSingleLine();setText(fields[7]) }
                    AlertDialog.Builder(this).setTitle("기기 이름").setView(input).setNegativeButton("취소",null)
                        .setPositiveButton("저장"){ _,_ ->
                            val value=input.text.toString().trim()
                            if(value.toByteArray().size in 1..18 && value.none{it.code<32}) send("N"+value)
                            else Toast.makeText(this,"이름은 UTF-8 기준 1~18바이트입니다",Toast.LENGTH_LONG).show()
                        }.show()
                }
                label("디스플레이",true)
                row("화면 방향    "+(fields[4].toInt()*90)+"°",pending.isEmpty()) {
                    AlertDialog.Builder(this).setItems(arrayOf("0°","90°","180°","270°")){_,i->send("R"+i)}.show()
                }
                toggle("FPS/ms 표시","F",5);toggle(if(fields[2] in listOf("0.2.0","0.3.0")) "나침반 HUD · 휴대폰 상단 방향(자북)" else "가로 눈금 HUD · DEMO","H",6)
                if(fields.size==9)toggle("펀 모드 · 네온 윤곽선","E",8)
                val captureSupported = fields[2] in listOf("0.2.0","0.3.0") || gatt?.getService(service)?.getCharacteristic(photoId)!=null
                row(if(pending=="photoDiscovery") "캡처 기능 확인 중" else "현재 화면 캡처", pending.isEmpty() && captureSupported){startPhoto()}
                label("변경한 설정은 기기에 자동 저장됩니다.")
                row("연결 해제"){ disconnect("연결 해제됨") }
            }
            1 -> { label("하드웨어",true);label("고유 번호    "+fields[0]);label("MCU    "+fields[1]);label("카메라    "+fields[3]);label("펌웨어 표시 출력    GC9A01 · 240 × 240");label("물리 패널 수    자동 감지 불가");label("통신    BLE");label("소프트웨어",true);label("펌웨어    "+fields[2]);label("앱    0.3.3") }
            2 -> listOf("설정 백업","설정 복원","BLE 무선 펌웨어 업데이트","펌웨어 백업","펌웨어 복원","기기 간 펌웨어 이전").forEach{row(it+"    추후 지원",false)}
        }
    }
    private var activeScan:ScanCallback?=null
    private fun newScanCallback():ScanCallback = object:ScanCallback(){
        override fun onScanResult(type:Int,result:ScanResult){runOnUiThread{
            if(activeScan!==this)return@runOnUiThread
            val d=result.device
            val identity=result.scanRecord?.getManufacturerSpecificData(65535) ?: return@runOnUiThread
            if(identity.size!=6)return@runOnUiThread
            val id=identity.joinToString(""){"%02X".format(it.toInt() and 255)}
            val name=result.scanRecord?.deviceName ?: found[id]?.second ?: "디스플레이"
            if(found[id]?.second!=name){ found[id]=d to name;redraw() }
        }}
        override fun onScanFailed(code:Int){runOnUiThread{
            if(activeScan!==this)return@runOnUiThread
            handler.removeCallbacks(stop)
            activeScan=null;scanning=false;status="검색 실패 ("+code+")";redraw()
        }}
    }
    private fun scan(){
        if(permissionsNeeded.any{checkSelfPermission(it)!=PackageManager.PERMISSION_GRANTED}){requestPermissions(permissionsNeeded,1);return}
        if(adapter?.isEnabled!=true){ status="휴대폰의 블루투스를 켜 주세요";redraw();return }
        found.clear();status="";scanning=true
        val scanner = adapter.bluetoothLeScanner ?: run { scanning=false;status="검색을 시작할 수 없습니다";redraw();return }
        val callback=newScanCallback()
        activeScan=callback
        scanner.startScan(listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(service)).build()),ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(),callback)
        handler.postDelayed(stop,15000);redraw()
    }
    override fun onRequestPermissionsResult(requestCode:Int,permissions:Array<out String>,grantResults:IntArray){
        super.onRequestPermissionsResult(requestCode,permissions,grantResults)
        if(requestCode==2){val g=permissionLink;permissionLink=null;if(g!=null && g===gatt)startPhoto();return}
        if(grantResults.isNotEmpty() && grantResults.all{it==0})scan() else {status="주변 기기 권한이 필요합니다";redraw()}
    }
    private fun stopScan(){
        handler.removeCallbacks(stop)
        val old=activeScan
        activeScan=null;scanning=false
        if(old!=null)adapter?.bluetoothLeScanner?.stopScan(old)
    }
    private fun disconnect(message:String){
        handler.removeCallbacks(timeout);val old=gatt;gatt=null;if(!CaptureService.detach(old)){old?.disconnect();old?.close()}
        retriedCatalog=false;waitingForInitialMtu=false;afterHeading=null;headingBusy=false;stopCompass();pending="";fields=emptyList();status=message;redraw()
    }
    private fun leave(){current=null;disconnect("")}
    private fun connect(d:BluetoothDevice){
        if(CaptureService.busy){status=CaptureService.message;redraw();return}
        stopScan();disconnect("");current=d;tab=0;status="연결 중";redraw()
        gatt=d.connectGatt(this,false,events,BluetoothDevice.TRANSPORT_LE);arm()
    }
    private var retriedCatalog=false
    private var waitingForInitialMtu=false
    private fun arm(){handler.removeCallbacks(timeout);handler.postDelayed(timeout,60000)}
    private fun read(g:BluetoothGatt){
        val svc=g.getService(service)
        val c=svc?.getCharacteristic(extendedId) ?: svc?.getCharacteristic(stateId)
        if(c==null || !g.readCharacteristic(c)) disconnect("설정을 읽을 수 없습니다")
    }
    private val events=object:BluetoothGattCallback(){
        override fun onConnectionStateChange(g:BluetoothGatt,s:Int,newState:Int){runOnUiThread{
            if(newState==BluetoothProfile.STATE_DISCONNECTED)CaptureService.active?.lost(g)
            if(g!==gatt)return@runOnUiThread
            if(s==0 && newState==BluetoothProfile.STATE_CONNECTED){if(!g.discoverServices())disconnect("서비스 검색 실패")}
            else disconnect("연결 해제됨 ("+s+")")
        }}
        override fun onServicesDiscovered(g:BluetoothGatt,s:Int){ runOnUiThread{
            if(g!==gatt)return@runOnUiThread
            if(pending=="photoDiscovery"){
                handler.removeCallbacks(timeout)
                pending=""
                if(s==0 && g.getService(service)?.getCharacteristic(photoId)!=null)startPhoto()
                else showDiscoveryProblem()
            } else if(s!=0){disconnect("서비스 검색 실패")}
            else if(fields.isEmpty() && !waitingForInitialMtu){
                waitingForInitialMtu=g.requestMtu(185)
                if(!waitingForInitialMtu)read(g)
            }
        }}
        override fun onMtuChanged(g:BluetoothGatt,mtu:Int,s:Int){runOnUiThread{if(g===gatt && waitingForInitialMtu){waitingForInitialMtu=false;read(g)}}}
        @Deprecated("legacy callback") override fun onCharacteristicRead(g:BluetoothGatt,c:BluetoothGattCharacteristic,s:Int){
            val data=c.value?.clone()?:byteArrayOf()
            if(c.uuid==photoId)runOnUiThread{CaptureService.active?.photoRead(g,data,s)} else received(g,data,s,c.uuid==extendedId)
        }
        override fun onCharacteristicRead(g:BluetoothGatt,c:BluetoothGattCharacteristic,v:ByteArray,s:Int){if(c.uuid==photoId)runOnUiThread{CaptureService.active?.photoRead(g,v,s)} else received(g,v,s,c.uuid==extendedId)}
        override fun onCharacteristicWrite(g:BluetoothGatt,c:BluetoothGattCharacteristic,s:Int){ runOnUiThread{
            if(c.uuid==photoId){CaptureService.active?.written(g,c,s);return@runOnUiThread}
            if(g!==gatt)return@runOnUiThread
            if(headingBusy && c.uuid==commandId){
                headingBusy=false
                handler.removeCallbacks(timeout)
                val action=afterHeading
                afterHeading=null
                if(action!=null)pending=""
                if(s!=0){status="방위 전송 실패 · BLE 상태 $s";redraw()}
                action?.invoke()
                return@runOnUiThread
            }

            if(s!=0){pending="";status="변경 실패 · 페어링 상태를 확인하세요";handler.removeCallbacks(timeout);redraw()}
            else handler.postDelayed({if(g===gatt)read(g)},120)
        }}
    }
    private fun received(g:BluetoothGatt,v:ByteArray,s:Int,extended:Boolean){runOnUiThread{
        if(g!==gatt)return@runOnUiThread
        val raw=v.toString(Charsets.UTF_8).split('|',limit=if(extended)9 else 8)
        val f=if(extended && raw.size==9 && raw[7] in listOf("0","1"))raw.take(7)+listOf(raw[8],raw[7]) else if(extended)emptyList() else raw
        if(s!=0 || f.size<8 || f[4] !in listOf("0","1","2","3")){disconnect("기기 정보 읽기 실패");return@runOnUiThread}
        if(f[2]=="0.3.0" && !extended){
            fields=emptyList();pending="";handler.removeCallbacks(timeout)
            if(!retriedCatalog){
                retriedCatalog=true
                status="펌웨어 변경 확인 · BLE 기능 목록 다시 검색 중";redraw()
                if(g.discoverServices()){arm();return@runOnUiThread}
            }
            disconnect("갤럭시에 이전 BLE 기능 목록이 남아 있습니다")
            if(foreground && !isFinishing)AlertDialog.Builder(this)
                .setTitle("기기 등록 갱신")
                .setMessage("블루투스 설정에서 "+f[7]+" 등록을 해제한 뒤 앱의 기기 목록에서 다시 검색해 주세요.")
                .setPositiveButton("블루투스 설정"){_,_->startActivity(android.content.Intent(android.provider.Settings.ACTION_BLUETOOTH_SETTINGS))}
                .setNegativeButton("닫기",null).show()
            return@runOnUiThread
        }
        fields=f
        syncCompass()
        val index=when(pending.firstOrNull()){'N'->7;'R'->4;'F'->5;'H'->6;'E'->8;else->-1}
        status=if(index<0)"블루투스 연결됨" else if(fields[index]==pending.drop(1))"연결됨 · 저장 확인" else "연결됨 · 변경 미확인"
        current?.let{found[f[0]]=it to f[7]}
        pending="";handler.removeCallbacks(timeout);redraw()
    }}
    private var afterHeading:(()->Unit)?=null
    private fun deferDuringHeading(action:()->Unit):Boolean {
        if(!headingBusy)return false
        if(afterHeading==null){
            afterHeading=action
            pending="waitingForHeading"
            status="방위 전송 후 요청을 처리합니다"
            redraw()
        }
        return true
    }
    private var headingBusy=false
    private var foreground=false
    private val transmitHeading:(Int)->Unit={degrees->
        val g=gatt
        if(g!=null && pending.isEmpty() && !headingBusy && fields.getOrNull(6)=="1"){
            val c=g.getService(service)?.getCharacteristic(commandId)
            if(c!=null){
                c.value="A%03d".format(java.util.Locale.ROOT,degrees).toByteArray()
                c.writeType=BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                headingBusy=g.writeCharacteristic(c)
                if(headingBusy)arm()
            }
        }
    }
    private fun stopCompass(){
        if(CompassService.deliver===transmitHeading){
            CompassService.deliver=null
            stopService(android.content.Intent(this,CompassService::class.java))
        }
    }
    private fun syncCompass(){
        if(gatt==null || fields.getOrNull(6)!="1" || fields.getOrNull(2) !in listOf("0.2.0","0.3.0")){stopCompass();return}
        if(!foreground || CompassService.deliver===transmitHeading)return
        CompassService.deliver=transmitHeading
        try {startForegroundService(android.content.Intent(this,CompassService::class.java))}
        catch(e:RuntimeException){CompassService.deliver=null;status="나침반 서비스 시작 실패";redraw()}
    }
    private val captureObserver:(String,Boolean)->Unit={text,done->
        status=text;if(done && pending=="photo")pending=""
        redraw()
    }
    override fun onResume(){super.onResume();CaptureService.observer=captureObserver;
        if(CaptureService.busy || (pending=="photo" && CaptureService.message.isNotEmpty())){status=CaptureService.message;if(!CaptureService.busy)pending="";redraw()}
        foreground=true;syncCompass()}
    override fun onConfigurationChanged(config:android.content.res.Configuration){
        super.onConfigurationChanged(config)
        redraw()
    }
    override fun onPause(){foreground=false;super.onPause()}
    private val photoId get()=CaptureService.photoId
    private fun showDiscoveryProblem(){
        status="휴대폰이 기기의 캡처 서비스를 찾지 못했습니다"
        redraw()
        AlertDialog.Builder(this).setTitle("캡처 서비스 재연결")
            .setMessage("재연결한 뒤 다시 캡처해 주세요. 같은 메시지가 반복되면 갤럭시 블루투스 설정에서 이 기기의 등록을 해제한 뒤 앱에서 다시 연결하세요.")
            .setPositiveButton("재연결"){_,_->current?.let{connect(it)}}.setNegativeButton("닫기",null).show()
    }
    private fun startPhoto(){
        if(CaptureService.busy)return
        if(deferDuringHeading { startPhoto() })return
        if(pending.isNotEmpty())return
        val active=gatt?:return
        if(active.getService(service)?.getCharacteristic(photoId)==null){
            pending="photoDiscovery";status="캡처 서비스를 다시 확인하고 있습니다";redraw()
            if(active.discoverServices())arm() else {pending="";showDiscoveryProblem()}
            return
        }
        if(Build.VERSION.SDK_INT>=33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED && !askedNotice){
            askedNotice=true
            permissionLink=active
            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS),2)
            return
        }
        pending="photo"
        try {CaptureService.launch(this,active);status="캡처 시작 중"}
        catch(e:RuntimeException){pending="";status="백그라운드 전송 시작 실패 · 앱을 열고 다시 시도하세요"}
        redraw()
    }
    private var askedNotice=false
    private var permissionLink:BluetoothGatt?=null
    private fun send(s:String){
        if(deferDuringHeading { send(s) })return
        if(pending.isNotEmpty())return
        val g=gatt?:return
        val c=g.getService(service)?.getCharacteristic(commandId)?:return
        pending=s;status="기기 확인 중 · 페어링 요청 시 기기 화면의 번호를 입력하세요";redraw();arm()
        c.writeType=BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT;c.value=s.toByteArray()
        if(!g.writeCharacteristic(c))disconnect("설정 전송 실패")
    }
    @Deprecated("activity back") override fun onBackPressed(){if(current!=null)leave() else super.onBackPressed()}
    override fun onDestroy(){stopCompass();stopScan();handler.removeCallbacksAndMessages(null);val old=gatt;gatt=null;if(!CaptureService.detach(old))old?.close();if(CaptureService.observer===captureObserver)CaptureService.observer=null;super.onDestroy()}
}

















