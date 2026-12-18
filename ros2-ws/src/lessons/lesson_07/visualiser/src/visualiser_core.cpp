// TODO: fix incapsulation and metrics

#include "visualiser/visualiser_core.hpp"

#include <utility>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <format>
#include <format>
#include <stdexcept>
#include <vector>

#include <sensor_msgs/image_encodings.hpp>

#include <yaml-cpp/yaml.h>

#include <cv_bridge/cv_bridge.hpp>

#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>

namespace visualiser {

DetectionVisualiserCore::DetectionVisualiserCore(
    const std::string & metadata_path,
    MetricsCallback metrics_callback
) 
    :   metrics_callback_(std::move(metrics_callback))
{
    if (metadata_path.empty()){
        throw std::invalid_argument(
            "Model metadata path must not be empty"
        );
    }

    load_classnames(metadata_path);
}


void DetectionVisualiserCore::load_classnames(
    const std::string & metadata_path
){

    const YAML::Node metadata = YAML::LoadFile(metadata_path);
    const YAML::Node names = metadata["names"];

    if (
        !names ||
        !names.IsMap() ||
        names.size() == 0
    ){
        throw std::runtime_error(
            "Invalid class names in model metadata: " +
            metadata_path
        );
    }

    class_names_.reserve(names.size());

    for (const auto & entry : names){
        class_names_.emplace(
            entry.first.as<std::string>(),
            entry.second.as<std::string>()
        );
    }
};


std::string DetectionVisualiserCore::get_classname(
    const std::string & class_id
){
    const auto it = class_names_.find(class_id);

    if (it == class_names_.end()){
        return "class" + class_id;
    }

    return it->second;
}


void DetectionVisualiserCore::draw_detections(
    cv::Mat & image,
    const DetectionArray & detections,
    const Params & params
){
    const cv::Scalar box_color(0, 255, 0);
    const cv::Scalar text_color(0, 255, 0);

    for (const auto & detection : detections.detections){

        if (detection.results.empty()){
            continue;
        }

        const auto bbox = detection.bbox;

        const double cx = bbox.center.position.x;
        const double cy = bbox.center.position.y;
        const double width = bbox.size_x;
        const double height = bbox.size_y;

        if (
            !std::isfinite(cx) ||
            !std::isfinite(cy) ||
            !std::isfinite(width) ||
            !std::isfinite(height) ||
            width <= 0 ||
            height <= 0
        ){
            continue;
        }

        const double x1 = std::clamp(
            cx - width / 2.0,
            0.0,
            static_cast<double>(image.cols)
        );
        const double x2 = std::clamp(
            cx + width / 2.0,
            0.0,
            static_cast<double>(image.cols)
        );
        const double y1 = std::clamp(
            cy - height / 2.0,
            0.0,
            static_cast<double>(image.rows)
        );
        const double y2 = std::clamp(
            cy + height / 2.0,
            0.0,
            static_cast<double>(image.rows)
        );

        if ( x2 <= x1 || y2 <= y1 ){
            continue;
        }

        const int left = static_cast<int>(std::floor(x1));
        const int top = static_cast<int>(std::floor(y1));
        const int right = static_cast<int>(std::ceil(x2));
        const int bottom = static_cast<int>(std::ceil(y2));

        const cv::Rect rect(
            left,
            top,
            right - left,
            bottom - top
        );

        cv::rectangle(
            image,
            rect,
            box_color,
            static_cast<int>(params.bbox_thickness)
        );


        const auto & hypothesis = detection.results.front().hypothesis;

        std::ostringstream label;

        if (params.show_class_name){
            label << get_classname(hypothesis.class_id);
        }

        if (params.show_confidence &&
            std::isfinite(hypothesis.score)
        ){
            if (params.show_class_name){

                label << " ";
            }

            label << std::fixed
                  << std::setprecision(2)
                  << hypothesis.score;
        }

        const std::string text = label.str();

        if (text.empty()){
            continue;
        }

        int baseline = 0;

        const auto text_size = cv::getTextSize(
            text,
            cv::FONT_HERSHEY_SIMPLEX,
            params.font_scale,
            1,
            &baseline
        );

        const int text_x = std::clamp(
            rect.x,
            0,
            std::max(0, image.cols - text_size.width)
        );

        const int text_y = std::clamp(
            rect.y - 5,
            std::min(text_size.height, image.rows - 1),
            image.rows - 1
        );

        cv::putText(
            image,
            text,
            cv::Point(text_x, text_y),
            cv::FONT_HERSHEY_SIMPLEX,
            params.font_scale,
            text_color,
            1,
            cv::LINE_AA
        );
    }    
}


auto DetectionVisualiserCore::render(
    const Image::ConstSharedPtr & image,
    const DetectionArray::ConstSharedPtr & detections,
    const Params & params
) -> CompressedImage::UniquePtr
{

    if (image->header.frame_id != detections->header.frame_id){
        throw std::runtime_error(
            "Image and detections headers missmatch"
        );
    }

    const auto callback_started = Clock::now();

    auto cv_image = cv_bridge::toCvShare(
        image,
        sensor_msgs::image_encodings::BGR8
    );
    

    if (cv_image->image.empty()){
        throw std::runtime_error(
            "recived empty image"
        );
    }

    cv_image->image.copyTo(drawing_buffer_);

    const auto drawing_started = Clock::now();

    draw_detections(
        drawing_buffer_,
        *detections,
        params
    );

    const auto drawing_finished = Clock::now();

    auto output = std::make_unique<CompressedImage>();

    output->header = image->header;
    output->format = "bgr8; jpeg compressed bgr8";

    const std::vector<int> encoding_params{
        cv::IMWRITE_JPEG_QUALITY,
        static_cast<int>(params.jpeg_quality)
    };

    const auto encoding_started = Clock::now();

    if (!cv::imencode(
        ".jpg",
        drawing_buffer_,
        output->data,
        encoding_params
    )){
        throw std::runtime_error(
            "JPEG encoding failed"
        );
    }

    const auto encoding_finished = Clock::now();

    const auto callback_finished = Clock::now();

    ++processed_frames_;

    const double drawing_ms = std::chrono::duration<double, std::milli>(
        drawing_finished - drawing_started
    ).count();

    const double encoding_ms = std::chrono::duration<double, std::milli>(
        encoding_finished - encoding_started
    ).count();

    const double callback_ms = std::chrono::duration<double, std::milli>(
        callback_finished - callback_started
    ).count();

    update_metrics(
        drawing_ms,
        encoding_ms,
        callback_ms
    );

    return output;
}


void DetectionVisualiserCore::reset_metrics()
{
    processed_frames_ = 0;
    failed_frames_ = 0;
    dropped_frames_ = 0;

    reset_metrics_window();
}


void DetectionVisualiserCore::reset_metrics_window()
{
    window_frames_ = 0;

    drawing_sum_ms_ = 0.0;
    encoding_sum_ms_ = 0.0;
    callback_sum_ms_ = 0.0;

    window_started_ = Clock::now();
}


void DetectionVisualiserCore::update_metrics(
        double drawing_ms,
        double encoding_ms,
        double callback_ms
){
    ++window_frames_;

    drawing_sum_ms_ += drawing_ms;
    encoding_sum_ms_ += encoding_ms;
    callback_sum_ms_ += callback_ms;

    const auto now = Clock::now();

    const double elapsed_sec = std::chrono::duration<double>(
        now - window_started_
    ).count();

    if (elapsed_sec < 5.0){
        return;
    }

    const double frames = static_cast<double>(window_frames_);
    const double fps = frames / elapsed_sec;

    const auto metrics = std::format(
        "FPS={:.2f} | "
        "drawing={:.2f} ms | "
        "encoding={:.2f} ms | "
        "callback={:.2f} ms | "
        "processed={} | failed={} | "
        "dropped={}",
        fps,
        drawing_sum_ms_ / frames,
        encoding_sum_ms_ / frames,
        callback_sum_ms_ / frames,
        processed_frames_,
        failed_frames_,
        dropped_frames_
    );

    if (metrics_callback_){
        metrics_callback_(metrics);
    }

    reset_metrics_window();
}

void DetectionVisualiserCore::record_failure()
{
    ++failed_frames_;
}

void DetectionVisualiserCore::record_drop()
{
    ++dropped_frames_;
}

std::size_t DetectionVisualiserCore::class_count()
{
    return class_names_.size();
}

} // namespace visualiser