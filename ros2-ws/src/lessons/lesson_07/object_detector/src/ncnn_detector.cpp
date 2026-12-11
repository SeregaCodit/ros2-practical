#include "object_detector/ncnn_detector.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <allocator.h>

#include <opencv2/imgproc.hpp>


namespace object_detector
{

namespace{

    using Clock = std::chrono::steady_clock;

    double elapsed_ms(
        Clock::time_point start,
        Clock::time_point end
    ){
        return std::chrono::duration<double, std::milli>(
            end - start
        ).count();
    }

} // namespace


NcnnDetector::NcnnDetector(
    const DetectorConfig & config)
    : config_(config)
{
    if (config_.input_size <= 0 ||
        config_.input_size % 32 != 0
    ){
        throw std::invalid_argument(
            "Input size must be a positive multiple of 32"
        );
    }

    if (config_.num_threads < 1){
        throw std::invalid_argument(
            "NCNN thread count must be positive"
        );
    }

    net_.opt.use_vulkan_compute = config_.vulcan_compute;
    net_.opt.num_threads = config_.num_threads;

    net_.opt.use_fp16_packed = config_.enable_fp16_opt;
    net_.opt.use_fp16_storage = config_.enable_fp16_opt;
    net_.opt.use_fp16_arithmetic = config_.enable_fp16_opt;
    net_.opt.use_bf16_storage = config_.enable_fp16_opt;

    if (net_.load_param(config_.model_param_path.c_str()) != 0){
        throw std::runtime_error(
            "Cannot load NCNN param: " +
            config_.model_param_path
        );
    }

    if (net_.load_model(config_.model_bin_path.c_str()) !=0){
        throw std::runtime_error(
            "Cannot load NCNN model: " + 
            config_.model_bin_path 
        );
    }
}


ncnn::Mat NcnnDetector::preprocess(
    const cv::Mat & img,
    LetterboxInfo & info
) const{

    if (
        img.empty() ||
        img.type() != CV_8UC3
    ){
        throw std::invalid_argument(
            "Expected non-empty BGR8 image"
        );
    }

    const int size = config_.input_size;

    const float scale = std::min(
        static_cast<float>(size) / img.cols,
        static_cast<float>(size) / img.rows
    );

    // resized w h
    const int resized_width = std::clamp(
        static_cast<int>(
            std::round(img.cols * scale)
        ),
        1,
        size
    );

    const int resized_height = std::clamp(
        static_cast<int>(
            std::round(img.rows * scale)
        ),
        1,
        size
    );

    // letterbox pads
    // 

    const int pad_x = (size - resized_width) / 2;
    const int pad_y = (size - resized_height) / 2;


    // resize src to input dim
    cv::Mat resized;

    cv::resize(
        img,
        resized,
        cv::Size(resized_width, resized_height),
        0.0,
        0.0,
        cv::INTER_LINEAR
    );

    // letterbox to resized 
    cv::Mat padded;
    cv::copyMakeBorder(
        resized,
        padded,
        pad_y,
        pad_y,
        pad_x,
        pad_x,
        cv::BORDER_CONSTANT,
        cv::Scalar(114, 114, 114)
    );

    info.scale = scale;
    info.pad_x = pad_x;
    info.pad_y = pad_y;

    // make input for MCNN model
    auto input = ncnn::Mat::from_pixels(
        padded.data,
        ncnn::Mat::PIXEL_BGR2RGB,
        padded.cols,
        padded.rows,
        static_cast<int>(padded.step)
    );
    
    if (input.empty()){
        throw std::runtime_error(
            "Failed to create NCNN input!"
        );
    }

    // normalize input from 0, 255 to 0, 1 range
    const float norm[3] = {
        1.0f / 255.0f,
        1.0f / 255.0f,
        1.0f / 255.0f,
    };

    input.substract_mean_normalize(
        nullptr,
        norm
    );

    return input;
}


float NcnnDetector::intersection_over_union(
        const cv::Rect2f & a,
        const cv::Rect2f & b
){

    /*   _____     
        |     | 
        | a   |
        |_____|
        |  |__|_<- intersection
        |  |     |        
        |  | b   |
        |  |__ __|
        |<------>|  
        union_area
    
    */

    const float intersection = (a & b).area();
    const float union_area = a.area() + b.area() - intersection;

    if (union_area <= 0.0f){
        return 0.0f;
    }

    return intersection / union_area;
}


std::vector<Detection> NcnnDetector::nms(
        std::vector<Detection> candidates,
        float threshold
) const {
    std::sort(
        candidates.begin(),
        candidates.end(),
        [](const Detection & a, const Detection & b){
            return a.confidence > b.confidence;
        }
    );

    std::vector<Detection> selected;

    selected.reserve(
        std::min(
            candidates.size(),
            config_.max_detections
        )
    );

    for (const auto & candidate : candidates){
        const bool suppressed = std::any_of(
            selected.begin(),
            selected.end(),
            [&candidate, threshold](const Detection & existing){
                return 
                    candidate.class_id == existing.class_id &&
                    intersection_over_union(
                        candidate.bbox,
                        existing.bbox
                    ) > threshold;
            }
        );

        if (!suppressed){
            selected.push_back(candidate);
        }

        if (selected.size() >= config_.max_detections){
            break;
        }
    }

    return selected;
}


std::vector<Detection> NcnnDetector::postprocess(
    const ncnn::Mat & net_output,
    const LetterboxInfo & info,
    const cv::Size & orig_size,
    float conf_thresold,
    float nms_threshold
) const {
    if (
        net_output.empty() ||
        net_output.dims != 2 ||
        net_output.elempack != 1 ||
        net_output.elemsize != sizeof(float)
    ){
        throw std::runtime_error(
            "Unexpected YOLO26 NCNN output: dims=" +
            std::to_string(net_output.dims) +
            ", w=" + std::to_string(net_output.w) +
            ", h=" + std::to_string(net_output.h) +
            ", elempack=" +
            std::to_string(net_output.elempack) +
            ", elemsize=" +
            std::to_string(net_output.elemsize)
        );
    }

    const float * center_x = net_output.row(0); 
    const float * center_y = net_output.row(1); 
    const float * width = net_output.row(2); 
    const float * height = net_output.row(3); 

    std::vector<Detection> candidates;
    candidates.reserve(net_output.w);

    for (int i = 0; i < net_output.w; ++i){
        int best_class = -1;
        float best_score = -1.0f;

        for (int cls = 0; cls < config_.num_classes; ++cls) {
            const float * scores = net_output.row(4 + cls);
            const float score = scores[i];

            if (std::isfinite(score) && score > best_score){
                best_score = score;
                best_class = cls;
            }
        }

        if (
            best_class < 0 ||
            best_score < conf_thresold ||
            best_score > 1.0f // greater than 100%
        ){
            continue;
        }

        const float cx = center_x[i];
        const float cy = center_y[i];
        const float w = width[i];
        const float h = height[i];

        if (
            !std::isfinite(cx) ||
            !std::isfinite(cy) ||
            !std::isfinite(w) ||
            !std::isfinite(h) ||
            w < 0.0f ||
            h < 0.0f
        ){
            continue;
        }

        candidates.push_back({
            best_class,
            best_score,
            cv::Rect2f(
                cx - w / 2.0f,
                cy - h / 2.0f,
                w,
                h
            )
        });
    }

        auto selected = nms (
        std::move(candidates),
        nms_threshold
    );

    std::vector<Detection> result;

    result.reserve(selected.size());

    const float im_width = 
        static_cast<float>(orig_size.width);
    const float im_height =
        static_cast<float>(orig_size.height);

    for (auto & detection : selected){
        const auto & bbox =detection.bbox;
        const float x1 = std::clamp(
            (bbox.x - info.pad_x) / info.scale,
            0.0f, im_width);
        const float y1 = std::clamp(
            (bbox.y - info.pad_y) / info.scale,
            0.0f, im_height);
        const float x2 = std::clamp(
            (bbox.x + bbox.width - info.pad_x) / info.scale,
            0.0f, im_width
        );
        const float y2 = std::clamp(
            (bbox.y + bbox.height - info.pad_y) / info.scale,
            0.0f, im_height
        );
        
        if (x2 <= x1 || y2 <= y1){
            continue;
        }

        detection.bbox = cv::Rect2f(
            x1,
            y1,
            x2 - x1,
            y2 - y1
        );

        result.push_back(detection);
    }

    return result;    
}

InferenceResult NcnnDetector::infer(
        const cv::Mat & bgr_img,
        float conf_threshold,
        float nms_threshold
    ) const {
        thread_local ncnn::UnlockedPoolAllocator blob_allocator;
        thread_local ncnn::PoolAllocator workspace_allocator;
        
        InferenceResult result;
        LetterboxInfo letterbox{};
        
        // preprocessing
        const auto t0 = Clock::now();
        
        auto input = preprocess(
            bgr_img,
            letterbox
        );

        // inference
        const auto t1 = Clock::now();

        auto extractor = net_.create_extractor();

        extractor.set_blob_allocator(&blob_allocator);

        extractor.set_workspace_allocator(&workspace_allocator);

        if (extractor.input(
            config_.input_blob.c_str(),
            input
        ) != 0){
            throw std::runtime_error(
                "NCNN input failed"
            );
        }

        ncnn::Mat output;

        if (extractor.extract(
            config_.output_blob.c_str(),
            output
        ) !=0){
            throw std::runtime_error(
                "NCNN inference failed"
            );
        }

        // postprocessing
        const auto t2 = Clock::now();

        result.detections = postprocess(
            output,
            letterbox,
            bgr_img.size(),
            conf_threshold,
            nms_threshold
        );

        const auto t3 = Clock::now();

        result.timings.preprocessing_ms = elapsed_ms(t0, t1);
        result.timings.inference_ms = elapsed_ms(t1, t2);
        result.timings.postprocessing_ms = elapsed_ms(t2, t3);

        return result;
    }

} // namespace object_detector