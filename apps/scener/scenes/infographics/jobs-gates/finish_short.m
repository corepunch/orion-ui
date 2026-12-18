#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>

static NSURL *url(const char *path) {
    return [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
}

static AVURLAsset *asset(const char *path) {
    return [AVURLAsset URLAssetWithURL:url(path) options:@{AVURLAssetPreferPreciseDurationAndTimingKey:@YES}];
}

static BOOL finishExport(AVAssetExportSession *job, const char *path) {
    job.outputURL = url(path);
    job.outputFileType = AVFileTypeMPEG4;
    job.shouldOptimizeForNetworkUse = YES;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [job exportAsynchronouslyWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_SEC))) {
        [job cancelExport];
        return NO;
    }
    if (job.status != AVAssetExportSessionStatusCompleted) NSLog(@"%@", job.error);
    return job.status == AVAssetExportSessionStatusCompleted;
}

static BOOL mux(const char *picture, const char *audio, const char *output) {
    AVMutableComposition *film = [AVMutableComposition composition];
    const char *parts[] = {picture,audio};
    AVMediaType types[] = {AVMediaTypeVideo,AVMediaTypeAudio};
    for (int i=0;i<2;i++) {
        __attribute__((objc_precise_lifetime)) AVURLAsset *source = asset(parts[i]);
        AVAssetTrack *track = [source tracksWithMediaType:types[i]].firstObject;
        NSError *error = nil;
        AVMutableCompositionTrack *dest=[film addMutableTrackWithMediaType:types[i] preferredTrackID:kCMPersistentTrackID_Invalid];
        if (!track || !dest || ![dest insertTimeRange:CMTimeRangeMake(kCMTimeZero,CMTimeMake(180,1))
                                               ofTrack:track atTime:kCMTimeZero error:&error]) {
            NSLog(@"Cannot add %s (%.5f s, track %.5f s): %@",parts[i],CMTimeGetSeconds(source.duration),CMTimeGetSeconds(track.timeRange.duration),error);
            return NO;
        }
    }
    return finishExport([[AVAssetExportSession alloc] initWithAsset:film presetName:AVAssetExportPresetPassthrough],output);
}

static BOOL compact(const char *input, const char *output, int bitrate) {
    AVURLAsset *a = asset(input);
    NSError *error = nil;
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:a error:&error];
    AVAssetWriter *writer = [AVAssetWriter assetWriterWithURL:url(output) fileType:AVFileTypeMPEG4 error:&error];
    if (!reader || !writer) { NSLog(@"%@",error); return NO; }
    writer.shouldOptimizeForNetworkUse=YES;
    dispatch_group_t group = dispatch_group_create();
    NSMutableArray *outputs=[NSMutableArray array], *inputs=[NSMutableArray array];
    for (AVMediaType type in @[AVMediaTypeVideo,AVMediaTypeAudio]) {
        BOOL video=[type isEqualToString:AVMediaTypeVideo];
        AVAssetTrack *track=[a tracksWithMediaType:type].firstObject;
        if (!track) return NO;
        NSDictionary *decode = video ? @{
            (id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
        } : nil;
        NSDictionary *encode = video ? @{
            AVVideoCodecKey:AVVideoCodecTypeH264, AVVideoWidthKey:@1280, AVVideoHeightKey:@720,
            AVVideoCompressionPropertiesKey:@{
                AVVideoAverageBitRateKey:@(bitrate), AVVideoExpectedSourceFrameRateKey:@24,
                AVVideoMaxKeyFrameIntervalKey:@48, AVVideoAllowFrameReorderingKey:@NO,
                AVVideoProfileLevelKey:AVVideoProfileLevelH264HighAutoLevel
            }
        } : nil;
        AVAssetReaderTrackOutput *ro=[AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:decode];
        ro.alwaysCopiesSampleData=NO;
        AVAssetWriterInput *wi=[AVAssetWriterInput assetWriterInputWithMediaType:type outputSettings:encode
                                                    sourceFormatHint:video?NULL:(__bridge CMFormatDescriptionRef)track.formatDescriptions.firstObject];
        if (![reader canAddOutput:ro] || ![writer canAddInput:wi]) return NO;
        [reader addOutput:ro]; [writer addInput:wi];
        [outputs addObject:ro]; [inputs addObject:wi];
    }
    if (![reader startReading] || ![writer startWriting]) { NSLog(@"%@ %@",reader.error,writer.error); return NO; }
    [writer startSessionAtSourceTime:kCMTimeZero];
    for (int i=0;i<2;i++) {
        AVAssetReaderTrackOutput *ro=outputs[i];
        AVAssetWriterInput *wi=inputs[i];
        __block BOOL done=NO;
        dispatch_group_enter(group);
        [wi requestMediaDataWhenReadyOnQueue:dispatch_queue_create(i==0?"short.picture":"short.sound",NULL) usingBlock:^{
            if (done) return;
            while (wi.readyForMoreMediaData) {
                @autoreleasepool {
                    CMSampleBufferRef sample=[ro copyNextSampleBuffer];
                    BOOL ok=sample && [wi appendSampleBuffer:sample];
                    if (sample) CFRelease(sample);
                    if (!ok) {
                        done=YES;
                        [wi markAsFinished];
                        dispatch_group_leave(group);
                        break;
                    }
                }
            }
        }];
    }
    if (dispatch_group_wait(group,dispatch_time(DISPATCH_TIME_NOW,300*NSEC_PER_SEC)) ||
        reader.status!=AVAssetReaderStatusCompleted) {
        NSLog(@"%@ %@",reader.error,writer.error);
        [reader cancelReading]; [writer cancelWriting]; return NO;
    }
    dispatch_semaphore_t done=dispatch_semaphore_create(0);
    [writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
    if (dispatch_semaphore_wait(done,dispatch_time(DISPATCH_TIME_NOW,60*NSEC_PER_SEC))) return NO;
    if (writer.status != AVAssetWriterStatusCompleted) NSLog(@"%@",writer.error);
    return writer.status == AVAssetWriterStatusCompleted;
}

static BOOL verify(AVAsset *a) {
    AVAssetTrack *v=[a tracksWithMediaType:AVMediaTypeVideo].firstObject;
    AVAssetTrack *s=[a tracksWithMediaType:AVMediaTypeAudio].firstObject;
    if(!v || !s || !CGSizeEqualToSize(v.naturalSize,CGSizeMake(1280,720)) ||
       fabs(CMTimeGetSeconds(a.duration)-180)>.004 || fabs(v.nominalFrameRate-24)>.001) return NO;
    for(AVAssetTrack *t in @[v,s]){
        BOOL video=(t==v);
        NSError *err=nil;
        AVAssetReader *reader=[AVAssetReader assetReaderWithAsset:a error:&err];
        AVAssetReaderTrackOutput *out=[AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:t outputSettings:
            video?@{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)}:
                  @{AVFormatIDKey:@(kAudioFormatLinearPCM),AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO}];
        out.alwaysCopiesSampleData=NO;
        if(![reader canAddOutput:out]) return NO;
        [reader addOutput:out];
        if(![reader startReading]) return NO;
        long samples=0; double tail=0; int peak=0;
        CMSampleBufferRef frame;
        while((frame=[out copyNextSampleBuffer])){
            double start=CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(frame));
            double length=CMTimeGetSeconds(CMSampleBufferGetDuration(frame));
            if(video && fabs(start-samples/24.0)>.004){ CFRelease(frame); return NO; }
            if(!isfinite(length)) length=CMSampleBufferGetNumSamples(frame)/(video?24.0:48000.0);
            tail=start+length; samples+=CMSampleBufferGetNumSamples(frame);
            if(!video){
                CMBlockBufferRef block=CMSampleBufferGetDataBuffer(frame);
                size_t size=block?CMBlockBufferGetDataLength(block):0;
                if(size){
                    int16_t pcm[8192];
                    size=MIN(size,sizeof(pcm));
                    if(!CMBlockBufferCopyDataBytes(block,0,size,pcm))
                        for(size_t n=0;n<size/sizeof(*pcm);n++) if(abs(pcm[n])>peak) peak=abs(pcm[n]);
                }
            }
            CFRelease(frame);
        }
        printf("%s: %ld samples, %.4f seconds%s\n",video?"Picture":"Sound",samples,tail,!video&&peak>1000?" (audible)":"");
        if(reader.status!=AVAssetReaderStatusCompleted || fabs(tail-180)>.06 ||
           (video?samples!=4320:peak<=1000)){ NSLog(@"%@",reader.error); return NO; }
    }
    return YES;
}

int main(int argc, const char **argv){
    @autoreleasepool {
        if(argc==3 && !strcmp(argv[1],"--check")) return !verify(asset(argv[2]));
        if(argc!=4) return 2;
        if(!strcmp(argv[1],"--compact")) return !compact(argv[2],argv[3],680000);
        return !mux(argv[1],argv[2],argv[3]);
    }
}
