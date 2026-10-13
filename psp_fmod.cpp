// PSP-native implementation of the small FMOD 3 subset used by the game.
// Output uses sceAudio, compressed music uses Sony's sceMp3 decoder, and WAV
// effects are decoded locally. This file deliberately does not use SDL_mixer.
#include "bb_diag.h"
#include "fmod.h"

#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <pspmp3.h>
#include <psputility.h>
#include <malloc.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {
const int kAudioRate = 44100;
const int kSoundChannels = 8; // PSP has eight ordinary hardware audio channels.
const int kAudioChunkFrames = 1024;
const int kMusicBufferBytes = 16 * 1024;
const int kMusicPcmBytes = 16 * (1152 / 2);
char g_audioError[160] = "audio backend not initialized";
volatile int g_audioReady = 0;
volatile int g_mp3ResourcesReady = 0;

void SetAudioError(const char *s) { std::snprintf(g_audioError, sizeof(g_audioError), "%s", s ? s : "audio error"); }

struct PcmData {
    short *samples = nullptr; // aligned, stereo, signed 16-bit at 44.1 kHz
    size_t frames = 0;
    size_t bytes = 0;
    ~PcmData() { if (samples) std::free(samples); }
};
} // namespace

struct FSOUND_SAMPLE { PcmData pcm; volatile int loops = 0; };
struct FSOUND_STREAM { char path[512]{}; int loops=0; volatile int stop=0; volatile int active=0; SceUID thread=-1; int result=0; };
struct FMUSIC_MODULE { int unused; };

namespace {

bool DecodeWavPcm(const unsigned char *fileBytes, size_t size, PcmData &out) {
    if (!fileBytes || size < 44 || std::memcmp(fileBytes, "RIFF", 4) || std::memcmp(fileBytes + 8, "WAVE", 4)) {
        SetAudioError("sample is not a RIFF/WAVE file"); return false;
    }
    unsigned int fmtTag = 0, channels = 0, rate = 0, bits = 0;
    const unsigned char *pcm = nullptr; size_t pcmBytes = 0;
    size_t pos = 12;
    while (pos + 8 <= size) {
        const unsigned char *chunk = fileBytes + pos;
        const unsigned int chunkSize = static_cast<unsigned int>(chunk[4]) |
            (static_cast<unsigned int>(chunk[5]) << 8) |
            (static_cast<unsigned int>(chunk[6]) << 16) |
            (static_cast<unsigned int>(chunk[7]) << 24);
        const size_t dataPos = pos + 8;
        if (chunkSize > size - dataPos) { SetAudioError("truncated WAV chunk"); return false; }
        if (!std::memcmp(chunk, "fmt ", 4)) {
            if (chunkSize < 16) { SetAudioError("short WAV fmt chunk"); return false; }
            const unsigned char *f = fileBytes + dataPos;
            fmtTag = f[0] | (f[1] << 8); channels = f[2] | (f[3] << 8);
            rate = static_cast<unsigned int>(f[4]) | (static_cast<unsigned int>(f[5]) << 8) |
                   (static_cast<unsigned int>(f[6]) << 16) | (static_cast<unsigned int>(f[7]) << 24);
            bits = f[14] | (f[15] << 8);
        } else if (!std::memcmp(chunk, "data", 4)) {
            pcm = fileBytes + dataPos; pcmBytes = chunkSize;
        }
        pos = dataPos + chunkSize + (chunkSize & 1u);
    }
    if (fmtTag != 1 || (channels != 1 && channels != 2) || !rate || (bits != 8 && bits != 16) || !pcm) {
        SetAudioError("only PCM WAV (8/16-bit mono/stereo) is supported by the PSP audio backend"); return false;
    }
    const size_t bytesPerSample = bits / 8;
    const size_t srcFrameBytes = bytesPerSample * channels;
    const size_t srcFrames = pcmBytes / srcFrameBytes;
    if (!srcFrames || srcFrames > (size_t)kAudioRate * 180u) { SetAudioError("WAV sample length is invalid or exceeds 3 minutes"); return false; }
    const size_t outFrames = (srcFrames * static_cast<size_t>(kAudioRate) + rate - 1) / rate;
    if (!outFrames || outFrames > (size_t)kAudioRate * 180u || outFrames > SIZE_MAX / (2 * sizeof(short))) {
        SetAudioError("decoded WAV sample exceeds PSP memory budget"); return false;
    }
    short *dst = static_cast<short *>(memalign(64, outFrames * 2 * sizeof(short)));
    if (!dst) { SetAudioError("out of memory decoding WAV sample"); return false; }
    auto getSample = [&](size_t frame, unsigned channel) -> int {
        if (frame >= srcFrames) frame = srcFrames - 1;
        const size_t ix = frame * srcFrameBytes + (channels == 1 ? 0 : channel) * bytesPerSample;
        if (bits == 8) return (static_cast<int>(pcm[ix]) - 128) << 8;
        const unsigned short raw = static_cast<unsigned short>(pcm[ix] | (pcm[ix + 1] << 8));
        return static_cast<short>(raw);
    };
    for (size_t i = 0; i < outFrames; ++i) {
        const unsigned long long posNum = static_cast<unsigned long long>(i) * rate;
        const size_t base = static_cast<size_t>(posNum / kAudioRate);
        const unsigned frac = static_cast<unsigned>((posNum % kAudioRate) * 65536u / kAudioRate);
        const size_t next = std::min(base + 1, srcFrames - 1);
        for (unsigned c = 0; c < 2; ++c) {
            const int a = getSample(base, c), b = getSample(next, c);
            const int v = a + static_cast<int>((static_cast<long long>(b - a) * frac) >> 16);
            dst[i * 2 + c] = static_cast<short>(std::max(-32768, std::min(32767, v)));
        }
    }
    out.samples = dst; out.frames = outFrames; out.bytes = outFrames * 2 * sizeof(short); return true;
}

bool LoadFileBytes(const char *path, unsigned char **outData, size_t *outSize) {
    *outData = nullptr; *outSize = 0;
    if (!path) { SetAudioError("null audio path"); return false; }
    FILE *f = std::fopen(path, "rb");
    if (!f) { SetAudioError("could not open audio file"); return false; }
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); SetAudioError("could not seek audio file"); return false; }
    long length = std::ftell(f);
    if (length <= 0 || length > 64 * 1024 * 1024L) { std::fclose(f); SetAudioError("audio file length out of range"); return false; }
    std::rewind(f);
    unsigned char *buf = static_cast<unsigned char *>(std::malloc(static_cast<size_t>(length)));
    if (!buf) { std::fclose(f); SetAudioError("out of memory loading audio file"); return false; }
    const size_t got = std::fread(buf, 1, static_cast<size_t>(length), f); std::fclose(f);
    if (got != static_cast<size_t>(length)) { std::free(buf); SetAudioError("short read loading audio file"); return false; }
    *outData = buf; *outSize = got; return true;
}

size_t Mp3FrameLength(const unsigned char *p, size_t remaining) {
    if (!p || remaining < 4) return 0;
    const unsigned int h = (static_cast<unsigned int>(p[0]) << 24) | (static_cast<unsigned int>(p[1]) << 16) | (static_cast<unsigned int>(p[2]) << 8) | p[3];
    if ((h & 0xffe00000u) != 0xffe00000u) return 0;
    const unsigned version = (h >> 19) & 3u, layer = (h >> 17) & 3u, bitrateIndex = (h >> 12) & 15u, sampleIndex = (h >> 10) & 3u, padding = (h >> 9) & 1u;
    if (version == 1 || layer != 1 || bitrateIndex == 0 || bitrateIndex == 15 || sampleIndex == 3) return 0;
    static const int mpeg1[16]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    static const int mpeg2[16]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const int rates[3]={44100,48000,32000};
    int rate=rates[sampleIndex]; if(version==2)rate/=2; else if(version==0)rate/=4;
    const int bitrate=(version==3?mpeg1[bitrateIndex]:mpeg2[bitrateIndex])*1000;
    const size_t len=static_cast<size_t>((version==3?144:72)*bitrate/rate+padding);
    return len>=4?len:0;
}
size_t FindMp3Offset(const char *path) {
    FILE *f=std::fopen(path,"rb"); if(!f)return SIZE_MAX;
    unsigned char buf[32768]; const size_t got=std::fread(buf,1,sizeof(buf),f); std::fclose(f);
    for(size_t i=0;i+4<got;++i){const size_t n=Mp3FrameLength(buf+i,got-i);if(!n||i+n+4>got)continue;if(Mp3FrameLength(buf+i+n,got-i-n))return i;}
    return SIZE_MAX;
}

struct ChannelState { volatile int active=0; volatile int stop=0; SceUID thread=-1; FSOUND_SAMPLE *sample=nullptr; int loops=0; int result=-1; };
ChannelState g_channels[kSoundChannels];

int SoundChannelThread(SceSize, void *argp) {
    int index=-1; if(argp) std::memcpy(&index,argp,sizeof(index));
    if(index<0||index>=kSoundChannels)return 0;
    ChannelState &ch=g_channels[index]; FSOUND_SAMPLE *sample=ch.sample;
    if(!sample||!sample->pcm.samples){ch.active=0;return 0;}
    const int hardware=sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,kAudioChunkFrames,PSP_AUDIO_FORMAT_STEREO);
    if(hardware<0){ch.result=hardware;ch.active=0;return 0;}
    short *output = static_cast<short *>(memalign(64, kAudioChunkFrames * 2 * sizeof(short)));
    if (!output) { sceAudioChRelease(hardware); ch.result=-1; ch.active=0; return 0; }
    size_t frame=0;
    while(!ch.stop && sample->pcm.frames) {
        const size_t count=std::min(static_cast<size_t>(kAudioChunkFrames),sample->pcm.frames-frame);
        if(count==0){if(ch.loops<0){frame=0;continue;}break;}
        // sceAudioOutputBlocking always reads the reserved sample count. Pad the
        // final partial block so it never reads beyond the decoded sample.
        std::memcpy(output, sample->pcm.samples + frame * 2, count * 2 * sizeof(short));
        if (count < static_cast<size_t>(kAudioChunkFrames))
            std::memset(output + count * 2, 0, (kAudioChunkFrames-count) * 2 * sizeof(short));
        if(sceAudioOutputBlocking(hardware,PSP_AUDIO_VOLUME_MAX,output)<0)break;
        frame+=count;
        if(frame>=sample->pcm.frames){if(ch.loops<0)frame=0;else break;}
    }
    std::free(output); sceAudioChRelease(hardware); ch.active=0; return 0;
}

struct MusicThreadArgs { struct FSOUND_STREAM *stream; };
int MusicThread(SceSize, void *argp);
}

namespace {
FSOUND_STREAM *g_currentMusicStream = nullptr;
int StopChannelInternal(int i) {
    if(i<0||i>=kSoundChannels)return -1;
    ChannelState &ch=g_channels[i];
    if(ch.thread>=0){ch.stop=1;sceKernelWaitThreadEnd(ch.thread,nullptr);sceKernelDeleteThread(ch.thread);ch.thread=-1;}
    ch.active=0;ch.stop=0;ch.sample=nullptr;ch.result=0;return 0;
}

bool FillMp3Stream(int fd,int handle) {
    unsigned char *dst=nullptr; long int writable=0,position=0;
    if(sceMp3GetInfoToAddStreamData(handle,&dst,&writable,&position)<0||!dst||writable<=0)return false;
    if(sceIoLseek32(fd,position,SEEK_SET)<0)return false;
    const int got=sceIoRead(fd,dst,writable);
    if(got<=0)return false;
    return sceMp3NotifyAddStreamData(handle,got)>=0;
}

int MusicThread(SceSize,void *argp) {
    FSOUND_STREAM *stream=nullptr; if(argp)std::memcpy(&stream,argp,sizeof(stream));
    if(!stream){return 0;}
    stream->active=1;stream->result=0;
    const SceUID fd=sceIoOpen(stream->path,PSP_O_RDONLY,0777);
    if(fd<0){SetAudioError("could not open MP3 music file");stream->result=-1;stream->active=0;return 0;}
    const int fileEnd=sceIoLseek32(fd,0,SEEK_END);const size_t start=FindMp3Offset(stream->path);
    if(fileEnd<=0||start==SIZE_MAX||start>=static_cast<size_t>(fileEnd)){
        sceIoClose(fd);SetAudioError("music file is not a supported MP3 stream");stream->result=-1;stream->active=0;return 0;
    }
    unsigned char *mp3Buf=static_cast<unsigned char *>(memalign(64,kMusicBufferBytes));
    short *pcmBuf=static_cast<short *>(memalign(64,kMusicPcmBytes));
    if(!mp3Buf||!pcmBuf){if(mp3Buf)std::free(mp3Buf);if(pcmBuf)std::free(pcmBuf);sceIoClose(fd);SetAudioError("out of memory for MP3 decoder buffers");stream->result=-1;stream->active=0;return 0;}
    SceMp3InitArg init{};init.mp3StreamStart=static_cast<int>(start);init.mp3StreamEnd=fileEnd;init.mp3Buf=mp3Buf;init.mp3BufSize=kMusicBufferBytes;init.pcmBuf=reinterpret_cast<unsigned char *>(pcmBuf);init.pcmBufSize=kMusicPcmBytes;
    int handle=sceMp3ReserveMp3Handle(&init);
    if(handle<0){std::free(mp3Buf);std::free(pcmBuf);sceIoClose(fd);SetAudioError("sceMp3ReserveMp3Handle failed");stream->result=handle;stream->active=0;return 0;}
    if(!FillMp3Stream(fd,handle)||sceMp3Init(handle)<0){sceMp3ReleaseMp3Handle(handle);std::free(mp3Buf);std::free(pcmBuf);sceIoClose(fd);SetAudioError("sceMp3Init failed");stream->result=-1;stream->active=0;return 0;}
    const int rate=sceMp3GetSamplingRate(handle);const int channels=sceMp3GetMp3ChannelNum(handle);
    int reserved=0;
    while(!stream->stop){
        if(sceMp3CheckStreamDataNeeded(handle)>0){
            if(!FillMp3Stream(fd,handle)){
                if(stream->loops<0){sceMp3ResetPlayPosition(handle);if(!FillMp3Stream(fd,handle))break;}
                else break;
            }
        }
        short *decoded=nullptr;const int bytes=sceMp3Decode(handle,&decoded);
        if(bytes>0 && decoded){
            if(!reserved){const int frames=bytes/(2*std::max(1,channels));const int rc=sceAudioSRCChReserve(std::max(256,frames),rate,channels);if(rc<0){SetAudioError("could not reserve PSP SRC music output");stream->result=rc;break;}reserved=1;}
            if(sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX,decoded)<0){stream->result=-1;break;}
            continue;
        }
        if (static_cast<unsigned int>(bytes)==0x80671402u || bytes==0) {
            if(stream->loops<0){sceMp3ResetPlayPosition(handle);if(!FillMp3Stream(fd,handle))break;continue;}
            break;
        }
        SetAudioError("sceMp3Decode failed");stream->result=bytes;break;
    }
    if(reserved)sceAudioSRCChRelease();
    sceMp3ReleaseMp3Handle(handle);std::free(mp3Buf);std::free(pcmBuf);sceIoClose(fd);stream->active=0;return 0;
}
}

extern "C" {
FSOUND_SAMPLE *FSOUND_Sample_Load(int, const char *source, unsigned int mode, int memlength) {
    if(!g_audioReady){SetAudioError("FSOUND_Init must be called before loading samples");return nullptr;}
    unsigned char *fileBytes=nullptr;size_t fileSize=0;
    if(mode & FSOUND_LOADMEMORY){ if(!source||memlength<=0){SetAudioError("invalid in-memory WAV buffer");return nullptr;} fileBytes=static_cast<unsigned char *>(std::malloc(static_cast<size_t>(memlength)));if(!fileBytes){SetAudioError("out of memory copying in-memory WAV");return nullptr;}std::memcpy(fileBytes,source,static_cast<size_t>(memlength));fileSize=static_cast<size_t>(memlength); }
    else if(!LoadFileBytes(source,&fileBytes,&fileSize))return nullptr;
    FSOUND_SAMPLE *sample=new(std::nothrow) FSOUND_SAMPLE{};
    const bool ok=sample&&DecodeWavPcm(fileBytes,fileSize,sample->pcm);
    std::free(fileBytes);
    if(!ok){delete sample;BB_DiagPrintf("[BB-AUDIO] native WAV load failed path='%s': %s\n",source?source:"(memory)",g_audioError);return nullptr;}
    sample->loops=0;return sample;
}
int FSOUND_PlaySound(int channel, FSOUND_SAMPLE *sample) {
    if(!g_audioReady||!sample||!sample->pcm.samples){SetAudioError("invalid sample or audio backend not initialized");return -1;}
    int index=channel;
    if (index < 0 || index >= kSoundChannels) {
        // Reap completed one-shot threads before looking for a free channel.
        // The kernel thread UID remains valid after its entry point returns, so
        // checking only active would otherwise leak one channel per sound.
        for (int i = 0; i < kSoundChannels; ++i) {
            if (g_channels[i].thread >= 0 && !g_channels[i].active)
                StopChannelInternal(i);
        }
        index = -1;
        for (int i = 0; i < kSoundChannels; ++i) {
            if (!g_channels[i].active && g_channels[i].thread < 0) {
                index = i;
                break;
            }
        }
    }
    if (index < 0) { SetAudioError("all PSP hardware sound channels are busy"); return -1; }
    StopChannelInternal(index); ChannelState &ch=g_channels[index]; ch.sample=sample; ch.loops=sample->loops ? -1 : 0; ch.stop=0; ch.result=0;
    ch.thread=sceKernelCreateThread("bb-sfx",SoundChannelThread,0x18,0x4000,PSP_THREAD_ATTR_USER,nullptr);
    if(ch.thread<0){ch.sample=nullptr;SetAudioError("could not create PSP sound thread");return -1;}
    ch.active=1;const int arg=index;const int rc=sceKernelStartThread(ch.thread,sizeof(arg),const_cast<int *>(&arg));
    if(rc<0){sceKernelDeleteThread(ch.thread);ch.thread=-1;ch.active=0;ch.sample=nullptr;SetAudioError("could not start PSP sound thread");return -1;}
    return index;
}
signed char FSOUND_Sample_SetLoopMode(FSOUND_SAMPLE *sample,unsigned int mode){if(!sample)return 0;sample->loops=(mode&FSOUND_LOOP_NORMAL)?1:0;for(int i=0;i<kSoundChannels;++i)if(g_channels[i].sample==sample)g_channels[i].loops=sample->loops?-1:0;return 1;}
signed char FSOUND_StopSound(int channel){if(channel<0){for(int i=0;i<kSoundChannels;++i)StopChannelInternal(i);return 1;}return StopChannelInternal(channel)==0?1:0;}
void FSOUND_Sample_Free(FSOUND_SAMPLE *sample){if(!sample)return;for(int i=0;i<kSoundChannels;++i)if(g_channels[i].sample==sample)StopChannelInternal(i);delete sample;}
unsigned int BB_FSOUND_Sample_GetDecodedBytes(FSOUND_SAMPLE *sample){return sample?static_cast<unsigned int>(std::min<size_t>(sample->pcm.bytes,0xffffffffu)):0u;}

FSOUND_STREAM *FSOUND_Stream_OpenFile(const char *filename,unsigned int mode,int){if(!g_audioReady||!filename){SetAudioError("audio not initialized or null stream path");return nullptr;}if(FindMp3Offset(filename)==SIZE_MAX){SetAudioError("music file is not a valid MP3 stream");return nullptr;}FSOUND_STREAM *s=new(std::nothrow) FSOUND_STREAM{};if(!s){SetAudioError("out of memory creating music stream");return nullptr;}std::snprintf(s->path,sizeof(s->path),"%s",filename);s->loops=(mode&FSOUND_LOOP_NORMAL)?-1:0;return s;}
int FSOUND_Stream_Play(int,FSOUND_STREAM *stream){if(!stream||!g_audioReady){SetAudioError("invalid stream or audio backend not initialized");return -1;}if(g_currentMusicStream && g_currentMusicStream!=stream)FSOUND_Stream_Stop(g_currentMusicStream);if(stream->thread>=0){stream->stop=1;sceKernelWaitThreadEnd(stream->thread,nullptr);sceKernelDeleteThread(stream->thread);stream->thread=-1;}stream->stop=0;stream->active=0;stream->thread=sceKernelCreateThread("bb-music",MusicThread,0x18,0x8000,PSP_THREAD_ATTR_USER|PSP_THREAD_ATTR_VFPU,nullptr);if(stream->thread<0){SetAudioError("could not create PSP music thread");return -1;}FSOUND_STREAM *arg=stream;const int rc=sceKernelStartThread(stream->thread,sizeof(arg),&arg);if(rc<0){sceKernelDeleteThread(stream->thread);stream->thread=-1;SetAudioError("could not start PSP music thread");return -1;}g_currentMusicStream=stream;return 0;}
signed char FSOUND_Stream_Stop(FSOUND_STREAM *stream){if(!stream)return 0;if(stream->thread>=0){stream->stop=1;sceKernelWaitThreadEnd(stream->thread,nullptr);sceKernelDeleteThread(stream->thread);stream->thread=-1;}stream->active=0;if(g_currentMusicStream==stream)g_currentMusicStream=nullptr;return 1;}
signed char FSOUND_Stream_Close(FSOUND_STREAM *stream){if(!stream)return 0;FSOUND_Stream_Stop(stream);delete stream;return 1;}

signed char FSOUND_Init(int,int,unsigned int){
    if(g_audioReady)return 1;
    int r=sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC);if(r<0){SetAudioError("could not load PSP AV codec module");return 0;}
    r=sceUtilityLoadModule(PSP_MODULE_AV_MP3);if(r<0){SetAudioError("could not load PSP MP3 module");return 0;}
    r=sceMp3InitResource();if(r<0){SetAudioError("sceMp3InitResource failed");return 0;}
    g_mp3ResourcesReady=1;g_audioReady=1;SetAudioError("no error");return 1;
}
void FSOUND_Close(){
    if(g_currentMusicStream)FSOUND_Stream_Stop(g_currentMusicStream);
    for(int i=0;i<kSoundChannels;++i)StopChannelInternal(i);
    g_audioReady=0;
    if(g_mp3ResourcesReady){sceMp3TermResource();g_mp3ResourcesReady=0;}
}
int FSOUND_GetError(){return 0;}
int FSOUND_GetChannelsPlaying(){int n=0;for(int i=0;i<kSoundChannels;++i)if(g_channels[i].active)++n;return n;}
signed char FSOUND_SetPriority(int,int){return 1;}

// The game data's active music manifests use MP3 streams. The legacy tracker
// entry points remain graceful stubs; no tracker backend was previously used
// by the PSP port and the game skips unavailable optional tracks.
FMUSIC_MODULE *FMUSIC_LoadSong(const char *){SetAudioError("tracker-module playback is not supported by the native PSP backend");return nullptr;}
signed char FMUSIC_PlaySong(FMUSIC_MODULE *){return 0;}
signed char FMUSIC_StopSong(FMUSIC_MODULE *){return 0;}
signed char FMUSIC_FreeSong(FMUSIC_MODULE *m){delete m;return 1;}
signed char FMUSIC_SetMasterVolume(FMUSIC_MODULE *,int){return 1;}
}
