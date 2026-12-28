# Only emit numeric aggregates. A session may reuse pair numbers after reboot.
function val(k,  i){for(i=1;i<=NF;i++)if(index($i,k "=")==1)return substr($i,length(k)+2);return ""}
function reset(   k){
 for(k in seen)delete seen[k]
 n=ok=sd=both=save=upload=admit=peak=over=active=missing=0
}
BEGIN{reset()}
/^pair=/ {
 n++
 if(val("status")=="200")ok++
 if(val("sd_ok")=="1")sd++
 p=val("pair"); s=val("screen")
 if(p+0>0 && !seen[p,s]++ && seen[p,(s=="TV"?"GamePad":"TV")])both++
 if(val("peak_ms")+0>peak)peak=val("peak_ms")+0
}
/^admission=/ { active=val("active_jobs")+0 }
/^trace=/ { over+=val("overflow")+0 }
/^press_ms=/ {
 d=val("decision")
 if(d=="admitted")admit++
 if(d=="save_busy")save++
 if(d=="upload_busy")upload++
}
/^net_end=/ {
 printf "Session %d (%.1f s) | pairs %d | SD %d/%d | HTTP 200 %d/%d | peak during capture/upload %d ms\n",++session,val("duration_ms")/1000,both,sd,n,ok,n,peak
 printf "Admitted %d | busy saving %d | busy uploading %d | trace overflow %d | active jobs at exit %d\n",admit,save,upload,over,active
 reset()
}
END{if(n)print "Trailing incomplete session excluded."}
