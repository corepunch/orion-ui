#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>

static NSURL *url(const char *path) {
  return [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
}

static BOOL verify(AVAsset *asset, int seconds, BOOL audio) {
  NSError *error = nil;
  AVAssetTrack *picture = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
  AVAssetTrack *sound = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
  if (!picture || (!!sound != audio) || !CGSizeEqualToSize(picture.naturalSize, CGSizeMake(1920,1080)) ||
      fabs(CMTimeGetSeconds(asset.duration) - seconds) > .001 || picture.nominalFrameRate != 24) return NO;
  for (AVAssetTrack *track in asset.tracks) {
    BOOL video = [track.mediaType isEqualToString:AVMediaTypeVideo];
    NSDictionary *settings = video ? @{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)} :
                                     @{AVFormatIDKey:@(kAudioFormatLinearPCM), AVLinearPCMBitDepthKey:@16,
                                       AVLinearPCMIsFloatKey:@NO, AVLinearPCMIsBigEndianKey:@NO, AVLinearPCMIsNonInterleaved:@NO};
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
    AVAssetReaderTrackOutput *output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:settings];
    output.alwaysCopiesSampleData = NO;
    if (![reader canAddOutput:output]) return NO;
    [reader addOutput:output];
    if (![reader startReading]) { NSLog(@"%@", reader.error); return NO; }
    int64_t count = 0;
    double end = 0;
    while (reader.status == AVAssetReaderStatusReading) {
      CMSampleBufferRef sample = [output copyNextSampleBuffer];
      if (!sample) break;
      double t = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
      if (video && fabs(t - count / 24.) > .002) {
        fprintf(stderr, "Unexpected timestamp %.6f at %lld\n", t, count);
        CFRelease(sample);
        return NO;
      }
      CMTime duration = CMSampleBufferGetDuration(sample);
      double secondsInBuffer = CMTIME_IS_NUMERIC(duration) ? CMTimeGetSeconds(duration)
                                : CMSampleBufferGetNumSamples(sample) / (video ? 24.0 : 44100.0);
      end = t + secondsInBuffer;
      count += CMSampleBufferGetNumSamples(sample);
      CFRelease(sample);
    }
    printf("%s %lld samples, end %.6f s\n", video ? "Video" : "Audio", count, end);
    if (reader.status != AVAssetReaderStatusCompleted || (video && count != seconds*24) ||
        !isfinite(end) || fabs(end - seconds) > .025) {
      NSLog(@"%@", reader.error);
      return NO;
    }
  }
  return YES;
}

int main(int argc, const char **argv) {
  @autoreleasepool {
    if (argc == 2) return !verify([AVURLAsset URLAssetWithURL:url(argv[1]) options:nil],10,NO);
    if (argc == 3 && !strcmp(argv[1],"--check")) return !verify([AVURLAsset URLAssetWithURL:url(argv[2]) options:nil],120,YES);
    if (argc != 4) return 2;
    AVMutableComposition *film = [AVMutableComposition composition];
    CMTimeRange range = CMTimeRangeMake(kCMTimeZero, CMTimeMake(120,1));
    for (int i = 1; i <= 2; i++) {
      AVMediaType type = i == 1 ? AVMediaTypeVideo : AVMediaTypeAudio;
      AVURLAsset *source = [AVURLAsset URLAssetWithURL:url(argv[i]) options:nil];
      AVAssetTrack *track = [source tracksWithMediaType:type].firstObject;
      if (!track) { fprintf(stderr,"Missing input track in %s\n", argv[i]); return 1; }
      NSError *error = nil;
      AVMutableCompositionTrack *dest = [film addMutableTrackWithMediaType:type preferredTrackID:kCMPersistentTrackID_Invalid];
      if (![dest insertTimeRange:range ofTrack:track atTime:kCMTimeZero error:&error]) {
        NSLog(@"%@", error);
        return 1;
      }
    }
    AVAssetExportSession *job = [[AVAssetExportSession alloc] initWithAsset:film presetName:AVAssetExportPresetPassthrough];
    job.outputURL = url(argv[3]);
    job.outputFileType = AVFileTypeMPEG4;
    job.shouldOptimizeForNetworkUse = YES;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [job exportAsynchronouslyWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 90*NSEC_PER_SEC))) {
      [job cancelExport];
      return 1;
    }
    if (job.status != AVAssetExportSessionStatusCompleted) { NSLog(@"%@",job.error); return 1; }
    return !verify([AVURLAsset URLAssetWithURL:job.outputURL options:nil],120,YES);
  }
}
