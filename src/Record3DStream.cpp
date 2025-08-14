#ifdef __APPLE__
    #include <Accelerate/Accelerate.h>
    #include <ImageIO/ImageIO.h>
    #include <CoreFoundation/CoreFoundation.h>
    #include <CoreGraphics/CoreGraphics.h>
    #include <compression.h>
    #include <sys/socket.h>  // for shutdown()
    #define USE_APPLE_COMPRESSION
#else
    #include <lzfse.h>
    #include "JPEGDecoder.h"
#endif

#include "../include/record3d/Record3DStream.h"
#include <usbmuxd.h>
#include <cstring>
#include <array>

#define NTOHL_(n) (((((unsigned long)(n) & 0xFF)) << 24) | \
                  ((((unsigned long)(n) & 0xFF00)) << 8) | \
                  ((((unsigned long)(n) & 0xFF0000)) >> 8) | \
                  ((((unsigned long)(n) & 0xFF000000)) >> 24))

/// The public part
namespace Record3D
{
    Record3DStream::Record3DStream()
    {
#ifndef USE_APPLE_COMPRESSION
        lzfseScratchBuffer_ = new uint8_t[lzfse_decode_scratch_size()];
#endif
    }

    Record3DStream::~Record3DStream()
    {
        Disconnect();
#ifndef USE_APPLE_COMPRESSION
        delete[] lzfseScratchBuffer_;
#endif
    }

    std::vector<DeviceInfo> Record3DStream::GetConnectedDevices()
    {
        usbmuxd_device_info_t* deviceInfoList;
        int numDevices = usbmuxd_get_device_list( &deviceInfoList );
        std::vector<DeviceInfo> availableDevices;

        for ( int devIdx = 0; devIdx < numDevices; devIdx++ )
        {
            const auto &dev = deviceInfoList[ devIdx ];
            if ( dev.conn_type != CONNECTION_TYPE_USB ) continue;

            DeviceInfo currDevInfo;
            currDevInfo.handle = dev.handle;
            currDevInfo.productId = dev.product_id;
            currDevInfo.udid = std::string( dev.udid );

            availableDevices.push_back( currDevInfo );
        }

        usbmuxd_device_list_free( &deviceInfoList );

        return availableDevices;
    }


    bool Record3DStream::ConnectToDevice(const DeviceInfo &$device)
    {
        std::lock_guard<std::mutex> guard{ apiCallsMutex_ };

        // Do not reconnect if we are already streaming.
        if ( connectionEstablished_.load())
        { return false; }

        // Ensure we are indeed connected before continuing.
        auto socketNo = usbmuxd_connect( $device.handle, DEVICE_PORT );
        if ( socketNo < 0 )
        { return false; }

        // We are successfully connected, start runloop.
        connectionEstablished_.store( true );
        socketHandle_ = socketNo;

        // Create thread that is going to execute runloop.
        runloopThread_ = std::thread( [&]
                                      {
                                          StreamProcessingRunloop();
                                      } );
        runloopThread_.detach();
        return true;
    }

    void Record3DStream::Disconnect()
    {
        std::lock_guard<std::mutex> guard{ apiCallsMutex_ };

        connectionEstablished_.store( false );

#ifdef __APPLE__
        // Then close socket
        if (socketHandle_ >= 0) {
            shutdown(socketHandle_, SHUT_RDWR);
            close(socketHandle_);
            socketHandle_ = -1;
        }
        
        if (runloopThread_.joinable()) {
            runloopThread_.join();
        }
#endif

        if ( onStreamStopped )
        {
            onStreamStopped();
        }
    }
}


/// The private part
namespace Record3D
{
    struct PeerTalkHeader
    {
        uint32_t a;
        uint32_t b;
        uint32_t c;
        uint32_t body_size;
    };

    struct Record3DHeader
    {
        uint32_t rgbWidth;
        uint32_t rgbHeight;
        uint32_t depthWidth;
        uint32_t depthHeight;
        uint32_t confidenceWidth;
        uint32_t confidenceHeight;
        uint32_t rgbSize;
        uint32_t depthSize;
        uint32_t confidenceMapSize;
        uint32_t miscSize;
        uint32_t deviceType;
    };

    void Record3DStream::StreamProcessingRunloop()
    {
        std::vector<uint8_t> rawMessageBuffer;
        uint32_t numReceivedData = 0;

        while ( connectionEstablished_.load())
        {
            // 1. Receive the PeerTalk header
            PeerTalkHeader ptHeader;
            numReceivedData = ReceiveWholeBuffer( socketHandle_, (uint8_t*) &ptHeader, sizeof( ptHeader ));
            uint32_t messageBodySize = NTOHL_( ptHeader.body_size );

            if ( numReceivedData != sizeof( ptHeader ))
            { break; }

            // 2. Receive the whole body
            if ( rawMessageBuffer.size() < messageBodySize )
            {
                rawMessageBuffer.resize( messageBodySize );
            }

            numReceivedData = ReceiveWholeBuffer( socketHandle_, (uint8_t*) rawMessageBuffer.data(),
                                                  messageBodySize );
            if ( numReceivedData != messageBodySize )
            { break; }

            // 3. Parse the body
            Record3DHeader record3DHeader;

            size_t offset = 0;
            size_t currSize = 0;

            // 3.1 Read the header of Record3D
            currSize = sizeof( Record3DHeader );
            memcpy((void*) &record3DHeader, rawMessageBuffer.data() + offset, currSize );
            currentDeviceType_ = (DeviceType)record3DHeader.deviceType;
            offset += currSize;

            // 3.2 Read intrinsic matrix coefficients
            currSize = sizeof( IntrinsicMatrixCoeffs );
            memcpy((void*) &rgbIntrinsicMatrixCoeffs_, rawMessageBuffer.data() + offset, currSize );
            offset += currSize;

            // 3.3 Read the camera pose data
            currSize = sizeof( CameraPose );
            memcpy( (void*) &cameraPose_, rawMessageBuffer.data() + offset, currSize );
            offset += currSize;

            // 3.3 Read and decode the RGB frame
            currSize = record3DHeader.rgbSize;
            int loadedWidth, loadedHeight, loadedChannels;
            uint8_t* rgbPixels = load_image_from_memory( rawMessageBuffer.data() + offset, currSize, &loadedWidth, &loadedHeight, &loadedChannels );
            size_t decompressedRGBDataSize = loadedWidth * loadedHeight * loadedChannels * sizeof(uint8_t);
            if ( RGBImageBuffer_.size() != decompressedRGBDataSize )
            {
                RGBImageBuffer_.resize(decompressedRGBDataSize);
            }
            memcpy( RGBImageBuffer_.data(), rgbPixels, decompressedRGBDataSize);
            free_image_data( rgbPixels );
            offset += currSize;

            // 3.4 Read and decompress the depth frame
            currSize = record3DHeader.depthSize;
            // Resize the decompressed depth image buffer
            size_t decompressedDepthDataSize = record3DHeader.depthWidth * record3DHeader.depthHeight * sizeof(float);
            if ( depthImageBuffer_.size() != decompressedDepthDataSize )
            {
                depthImageBuffer_.resize(decompressedDepthDataSize);
            }

            DecompressBuffer(rawMessageBuffer.data() + offset, currSize, depthImageBuffer_);
            offset += currSize;

            // 3.5 Read and decompress the confidence frame corresponding to the depth frame
            currSize = record3DHeader.confidenceMapSize;
            // Resize the decompressed confidence image buffer
            size_t decompressedConfidenceDataSize = record3DHeader.confidenceWidth * record3DHeader.confidenceHeight * sizeof(uint8_t);
            if ( confidenceImageBuffer_.size() != decompressedConfidenceDataSize )
            {
                confidenceImageBuffer_.resize(decompressedConfidenceDataSize);
            }

            DecompressBuffer(rawMessageBuffer.data() + offset, currSize, confidenceImageBuffer_);
            offset += currSize;

            // 3.6 Read the misc buffer
            if ( record3DHeader.miscSize > 0 )
            {
                currSize = record3DHeader.miscSize;

                miscBuffer_.resize( currSize );
                memcpy(miscBuffer_.data(), rawMessageBuffer.data() + offset, currSize );

                offset += currSize;
            }

            if ( onNewFrame )
            {
                currentFrameRGBWidth_ = record3DHeader.rgbWidth;
                currentFrameRGBHeight_ = record3DHeader.rgbHeight;

                currentFrameDepthWidth_ = record3DHeader.depthWidth;
                currentFrameDepthHeight_ = record3DHeader.depthHeight;

                currentFrameConfidenceWidth_ = record3DHeader.confidenceWidth;
                currentFrameConfidenceHeight_ = record3DHeader.confidenceHeight;

#ifdef PYTHON_BINDINGS_BUILD
                onNewFrame( );
#else
                onNewFrame( RGBImageBuffer_,
                            depthImageBuffer_,
                            confidenceImageBuffer_,
                            miscBuffer_,
                            record3DHeader.rgbWidth,
                            record3DHeader.rgbHeight,
                            record3DHeader.depthWidth,
                            record3DHeader.depthHeight,
                            record3DHeader.confidenceWidth,
                            record3DHeader.confidenceHeight,
                            currentDeviceType_,
                            rgbIntrinsicMatrixCoeffs_,
                            cameraPose_ );
#endif
            }
        }

        Disconnect();
    }

    uint8_t* Record3DStream::DecompressBuffer(const uint8_t* $compressedBuffer, size_t $compressedBufferSize, std::vector<uint8_t> &$destinationBuffer)
    {
    #ifdef USE_APPLE_COMPRESSION
        size_t outSize = compression_decode_buffer(
            static_cast<uint8_t*>($destinationBuffer.data()),
            $destinationBuffer.size(),
            $compressedBuffer,
            $compressedBufferSize,
            nullptr,
            COMPRESSION_LZFSE
        );
    #else
        size_t outSize = lzfse_decode_buffer(
            static_cast<uint8_t*>($destinationBuffer.data()),
            $destinationBuffer.size(),
            $compressedBuffer,
            $compressedBufferSize,
            lzfseScratchBuffer_
        );
    #endif
        if ( outSize != $destinationBuffer.size() )
        {
#if DEBUG
            fprintf( stderr, "Decompression error!\n" );
#endif
            return nullptr;
        }

        return reinterpret_cast<uint8_t*>( $destinationBuffer.data() );
    }

    uint32_t Record3DStream::ReceiveWholeBuffer(int $socketHandle, uint8_t* $outputBuffer, uint32_t $numBytesToRead)
    {
        uint32_t numTotalReceivedBytes = 0;
        while ( numTotalReceivedBytes < $numBytesToRead )
        {
            uint32_t numRestBytes = $numBytesToRead - numTotalReceivedBytes;
            uint32_t numActuallyReceivedBytes = 0;
            if ( 0 != usbmuxd_recv( $socketHandle, (char*) ($outputBuffer + numTotalReceivedBytes), numRestBytes,
                                    &numActuallyReceivedBytes ))
            {
#if DEBUG
                fprintf( stderr, "ERROR WHILE RECEIVING DATA!\n" );
#endif
                return numTotalReceivedBytes;
            }
            numTotalReceivedBytes += numActuallyReceivedBytes;
        }

        return numTotalReceivedBytes;
    }

    uint8_t* Record3DStream::load_image_from_memory(const uint8_t* buffer, size_t buffer_size,
                                                    int* width, int* height, int* channels) {
    #ifdef __APPLE__
        *channels = 4;  // Always RGBA for Metal on Apple
        // Since we know it's always JPEG, we can optimize
        CFDataRef imageData = CFDataCreateWithBytesNoCopy(NULL, buffer, buffer_size, kCFAllocatorNull);
        if (!imageData) return nullptr;
        
        // JPEG-specific options for faster decoding
        const void* keys[] = { 
            kCGImageSourceShouldCache,
            kCGImageSourceShouldCacheImmediately,
            kCGImageSourceCreateThumbnailFromImageAlways
        };
        const void* values[] = { 
            kCFBooleanFalse,  // Don't cache source
            kCFBooleanTrue,   // But decode immediately
            kCFBooleanFalse   // Not a thumbnail
        };
        CFDictionaryRef options = CFDictionaryCreate(NULL, keys, values, 3,
                                                    &kCFTypeDictionaryKeyCallBacks,
                                                    &kCFTypeDictionaryValueCallBacks);
        
        CGImageSourceRef imageSource = CGImageSourceCreateWithData(imageData, options);
        CFRelease(options);
        CFRelease(imageData);
        if (!imageSource) return nullptr;
        
        CGImageRef cgImage = CGImageSourceCreateImageAtIndex(imageSource, 0, NULL);
        CFRelease(imageSource);
        if (!cgImage) return nullptr;
        
        *width = (int)CGImageGetWidth(cgImage);
        *height = (int)CGImageGetHeight(cgImage);
        
        // RGBA setup - optimized for Metal
        size_t bytesPerRow = (*width) * 4;
        size_t dataSize = (*height) * bytesPerRow;
        
        // Page-aligned allocation for Metal (4096 byte alignment)
        // This allows zero-copy Metal texture creation
        void* pixels = nullptr;
        if (posix_memalign(&pixels, getpagesize(), dataSize) != 0) {
            CGImageRelease(cgImage);
            return nullptr;
        }
        
        // Device RGB, non-premultiplied alpha, RGBA8 format
        // This matches MTLPixelFormatRGBA8Unorm exactly
        CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
        CGBitmapInfo bitmapInfo = kCGBitmapByteOrder32Big | kCGImageAlphaNoneSkipLast;
        
        CGContextRef context = CGBitmapContextCreate(
            pixels, *width, *height, 8, bytesPerRow, colorSpace, bitmapInfo);
        
        if (context) {
            // No interpolation since we're not scaling
            CGContextSetInterpolationQuality(context, kCGInterpolationNone);
            
            // Fast path for blitting
            CGContextSetBlendMode(context, kCGBlendModeCopy);
            
            // Set opaque alpha since JPEG has no transparency
            CGContextSetAlpha(context, 1.0);
            
            CGContextDrawImage(context, CGRectMake(0, 0, *width, *height), cgImage);
            CGContextRelease(context);
            
            set_alpha_channel((uint8_t*)pixels, *width, *height);
        } else {
            free(pixels);
            pixels = nullptr;
        }
        
        CGColorSpaceRelease(colorSpace);
        CGImageRelease(cgImage);
        
        return (uint8_t*)pixels;
    #else
        // Non-Apple platforms: Load as RGB (no alpha needed)
        return stbi_load_from_memory(buffer, buffer_size, width, height, channels, STBI_rg ); // 3 = RGB
    #endif
    }

    void Record3DStream::free_image_data(uint8_t* pixels) {
    #ifdef __APPLE__
        free(pixels);
    #else
        stbi_image_free(pixels);
    #endif
    }

    #ifdef __APPLE__
    void Record3DStream::set_alpha_channel(uint8_t* pixels, int width, int height) {
        size_t numPixels = width * height;
        for (size_t i = 0; i < numPixels; i++) {
            pixels[i * 4 + 3] = 255;
        }
    }
    #endif
}
