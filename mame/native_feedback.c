/* Native hardware capture: exact endpoint names, raw CoreMIDI packets.
 * Optional --priority also plays short channel 3 notes. No store/flash commands. */
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdint.h>

#include <signal.h>

static volatile sig_atomic_t stopped;
static void cancel(int sig) { (void)sig; stopped=1; }

/* Protected by the same stdout lock as packet logging. Only the first
 * snapshot after the edit may trigger an edge. Never send in the callback. */
static const Byte header[]={0xf0,0x7d,'M','K','S',1,2,1};
static int watching, position, failed;
static Byte snapshot[52];
static void observe(Byte b) {
    if (!watching || b>=0xf8 || failed || position==52) return;
    if ((position<8 && b!=header[position]) ||
        (position>=8 && position<51 && b>=128) ||
        (position>=40 && position<50 && b>=64) ||
        (position==50 && b>=16) || (position==51 && b!=0xf7)) {
        failed=1;
        return;
    }
    snapshot[position++]=b;
}
static double origin;
static double seconds(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static void receive(const MIDIPacketList *list, void *ctx, void *conn) {
    (void)ctx; (void)conn;
    const MIDIPacket *p = &list->packet[0];
    flockfile(stdout);
    for (UInt32 i=0; i<list->numPackets; ++i) {
        printf("RX %.6f %llu %u ", seconds()-origin,
               (unsigned long long)p->timeStamp, (unsigned)p->length);
        for (UInt16 j=0; j<p->length; ++j) { printf("%02X", p->data[j]); observe(p->data[j]); }
        puts(""); p=MIDIPacketNext(p);
    }
    fflush(stdout); funlockfile(stdout);
}
static MIDIEndpointRef endpoint(int source, const char *wanted) {
    ItemCount n=source?MIDIGetNumberOfSources():MIDIGetNumberOfDestinations();
    MIDIEndpointRef match=0;
    unsigned matches=0;
    for (ItemCount i=0; i<n; ++i) {
        MIDIEndpointRef e=source?MIDIGetSource(i):MIDIGetDestination(i);
        CFStringRef s=NULL;
        char name[512]="";
        if (!MIDIObjectGetStringProperty(e,kMIDIPropertyDisplayName,&s) && s) {
            CFStringGetCString(s,name,sizeof(name),kCFStringEncodingUTF8);
            CFRelease(s);
        }
        printf("PORT %s %s\n",source?"IN":"OUT",name);
        if (wanted && !strcmp(wanted,name)) {match=e; ++matches;}
    }
    return matches==1?match:0;
}
static void wait_seconds(double duration) {
    double deadline=seconds()+duration;
    double remaining;
    while (!stopped && (remaining=deadline-seconds())>0)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,remaining<.05?remaining:.05,false);
}
static int transmit(MIDIPortRef port, MIDIEndpointRef dest, const char *kind, const char *label,
                const Byte *bytes, size_t n) {
    MIDIPacketList list;
    if (!MIDIPacketListAdd(&list,sizeof(list),MIDIPacketListInit(&list),0,n,bytes)) return 1;
    flockfile(stdout);
    printf("%s %.6f %s ",kind,seconds()-origin,label);
    for(size_t i=0;i<n;++i) printf("%02X",bytes[i]);
    puts(""); fflush(stdout); funlockfile(stdout);
    OSStatus rc=MIDISend(port,dest,&list);
    if(rc) {printf("ERROR MIDISend %d\n",(int)rc); return 1;}
    return 0;
}
static int send(MIDIPortRef port,MIDIEndpointRef dest,const char *label,const Byte *bytes,size_t n) {
    if (stopped || transmit(port,dest,"TX",label,bytes,n)) return 1;
    wait_seconds(5);
    return stopped;
}

static int wait_for_bytes(int required, double duration) {
    double deadline=seconds()+duration;
    do {
        flockfile(stdout);
        int count=position, bad=failed;
        funlockfile(stdout);
        if (bad || stopped) return 1;
        if (count>=required) return required==8 && count==52;
        struct timespec pause={0,250000};
        nanosleep(&pause,NULL);
    } while (seconds()<deadline);
    return 1;
}

static int play(MIDIPortRef port,MIDIEndpointRef dest,Byte key,int on) {
    Byte event[]={on?0x92:0x82,key,on?64:0};
    return transmit(port,dest,"EDGE",on?"On":"Off",event,sizeof(event));
}

static int priority(MIDIPortRef port,MIDIEndpointRef dest) {
    const Byte a1[]={0xc2,0},a2[]={0xc2,1};
    const Byte keys[]={60,64,67,72};
    const char *trials[]={"Control80","Control96","Start80","Release96","Chord80","Paced96","Recall80"};
    Byte controls[2][52];
    Byte cutoff[]={0xf0,0x41,0x36,2,0x24,0x20,1,0x22,80,0xf7};
    int held=0;
    signal(SIGINT,cancel);
    signal(SIGTERM,cancel);
    puts("READY PRIORITY channel 3, Ctrl-C to stop");
    wait_seconds(2);
    if (send(port,dest,"Prime_A1",a1,2)) return 1;
    /* The first edit changes the modified-Tone indicator on later frames. */
    cutoff[8]=68;
    if (send(port,dest,"Warmup68",cutoff,sizeof(cutoff))) return 1;
    enum { START=2, RELEASE, CHORD, PACED, RECALL };
    for (int i=0;i<=RECALL;++i) {
        if (stopped) goto abort;
        if (i==RELEASE) {
            held=1;
            if (play(port,dest,keys[0],1)) goto abort;
            wait_seconds(.2);
        }
        cutoff[8]=i%2?96:80;
        flockfile(stdout);
        watching=1; position=failed=0;
        funlockfile(stdout);
        if (stopped || transmit(port,dest,"TX",trials[i],cutoff,sizeof(cutoff))) goto abort;
        if (i>=START) {
            if (wait_for_bytes(8,.5) || stopped) {
                puts("STOP no usable open display header");
                goto abort;
            }
            if (i==RELEASE) {
                if (play(port,dest,keys[0],0)) goto abort;
                held=0;
            } else {
                int voices=i==CHORD?4:1, pairs=i==PACED?8:1;
                for (int j=0;j<pairs;++j) {
                    for (int k=0;k<voices;++k) {
                        if (stopped) goto abort;
                        held|=1<<k;
                        if (play(port,dest,keys[k],1)) goto abort;
                    }
                    wait_seconds(i==RECALL?.005:i==PACED?.025:.15);
                    for (int k=0;k<voices;++k) {
                        if (play(port,dest,keys[k],0)) goto abort;
                        held&=~(1<<k);
                    }
                    if (i==PACED) wait_seconds(.025);
                }
                if (i==RECALL && (stopped || transmit(port,dest,"EDGE","Takeover_A2",a2,2))) goto abort;
            }
        }
        if (wait_for_bytes(52,2)) {
            puts("STOP missing or invalid display");
            goto abort;
        }
        flockfile(stdout);
        watching=0;
        funlockfile(stdout);
        if (memcmp(snapshot+24,"52 VCF FREQ",11) ||
            memcmp(snapshot+38,i%2?"\x07\x04":"\x06\x02",2)) {
            puts("STOP unexpected cutoff screen");
            goto abort;
        }
        if (i<START) memcpy(controls[i],snapshot,52);
        if ((i==1 && !memcmp(controls[0],controls[1],52)) ||
            memcmp(controls[i%2],snapshot,52)) {
            puts("STOP display differs from control or controls identical");
            goto abort;
        }
        wait_seconds(3);
    }
    if (send(port,dest,"Final_A1",a1,2)) return 1;
    puts("COMPLETE");
    return 0;
abort:
    for (int k=0;k<4;++k) if (held & (1<<k)) play(port,dest,keys[k],0);
    puts("STOP incomplete run, check releases and recall A1 manually");
    return 1;
}
int main(int argc,char **argv) {
    setvbuf(stdout,NULL,_IOLBF,0);
    int notes=argc==4 && !strcmp(argv[3],"--priority");
    if(argc!=2 && argc!=3 && !notes) return 1;
    int listing=argc==2 && !strcmp(argv[1],"--list");
    if(argc==2 && !listing) return 1;
    MIDIClientRef client=0;
    MIDIPortRef in=0,out=0;
    OSStatus rc=MIDIClientCreate(CFSTR("MKS70 native feedback"),NULL,NULL,&client);
    if(rc || !client) {printf("BLOCKED MIDIClientCreate %d\n",(int)rc);return 2;}
    MIDIEndpointRef src=endpoint(1,listing?NULL:argv[1]);
    MIDIEndpointRef dst=endpoint(0,listing?NULL:argv[2]);
    int result=1;
    if(listing){result=0;goto done;}
    if(!src || !dst){puts("ERROR missing or ambiguous exact endpoint name; no MIDI sent");goto done;}
    origin=seconds();
    if((rc=MIDIInputPortCreate(client,CFSTR("Raw capture"),receive,NULL,&in)) ||
       (rc=MIDIOutputPortCreate(client,CFSTR("Temporary edits"),&out)) ||
       (rc=MIDIPortConnectSource(in,src,NULL))) {
        printf("ERROR opening ports %d\n",(int)rc);goto done;
    }
    if(notes){result=priority(out,dst);goto done;}
    puts("READY raw packet capture; 5 seconds between commands");
    wait_seconds(2);
    const Byte a1[]={0xC2,0}, a2[]={0xC2,1};
    const Byte ta[]={0xF0,0x41,0x36,2,0x24,0x30,1,0x1D,40,0xF7};
    const Byte tb[]={0xF0,0x41,0x36,2,0x24,0x30,1,0x26,48,0xF7};
    Byte cutoff[]={0xF0,0x41,0x36,2,0x24,0x20,1,0x22,13,0xF7};
    if(send(out,dst,"Prime_A1",a1,sizeof(a1)))goto done;
    for(int r=0;r<3;r++){
        char label[64];
        snprintf(label,sizeof(label),"Patch_A2_%d",r+1);
        if(send(out,dst,label,a2,sizeof(a2)))goto done;
        snprintf(label,sizeof(label),"Tone_A_41_%d",r+1);
        if(send(out,dst,label,ta,sizeof(ta)))goto done;
        snprintf(label,sizeof(label),"Tone_B_49_%d",r+1);
        if(send(out,dst,label,tb,sizeof(tb)))goto done;
        cutoff[8]=(Byte)(13+r*3);
        snprintf(label,sizeof(label),"Cutoff_A_raw%d_%d",cutoff[8],r+1);
        if(send(out,dst,label,cutoff,sizeof(cutoff)))goto done;
        snprintf(label,sizeof(label),"Patch_A1_%d",r+1);
        if(send(out,dst,label,a1,sizeof(a1)))goto done;
    }
    puts("SETTLE 10 extra seconds");
    wait_seconds(10);puts("COMPLETE");result=0;
done:
    if(in)MIDIPortDispose(in);
    if(out)MIDIPortDispose(out);
    MIDIClientDispose(client);
    return result;
}
